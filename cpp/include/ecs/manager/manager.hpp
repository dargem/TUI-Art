#pragma once
#include <algorithm>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/query/query.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {
template <typename T>
concept TableQueryable = requires(T t) {
    T::RelevantTablesComponents;
    t.getTable();
};

template <typename T>
concept HasComponentTypePack = requires { typename std::remove_cvref_t<T>::ComponentTypePack; };

namespace detail {
// How many of the tables hold exactly the components in CsPack, in any order
template <typename CsPack, typename... Tables>
inline constexpr std::size_t MatchingTableCount =
    (std::size_t{0} + ... +
     static_cast<std::size_t>(IsPermutationPacks<CsPack, typename Tables::ComponentTypePack>));

// Index of the first table holding exactly the components in CsPack, in any order
template <typename CsPack, typename... Tables>
consteval std::size_t matchingTableIndex() {
    constexpr bool matches[]{IsPermutationPacks<CsPack, typename Tables::ComponentTypePack>...,
                             false};
    std::size_t i{};
    while (!matches[i]) {
        ++i;
    }
    return i;
}
}  // namespace detail

// True when exactly one of the tables can hold an entity made of the components in CsPack.
// Zero means no table has that archetype, two or more means it's ambiguous which to use
template <typename CsPack, typename... Tables>
concept HasOneMatchingTable = detail::MatchingTableCount<CsPack, Tables...> == 1;

template <typename T, typename Q, typename R>
class Manager {
    static_assert(false, "Improper instantiation of manager");
};

// Tables, Queries & Resources, Resources cannot be components
template <typename... Ts, typename... Qs, typename... Rs>
    requires((HasComponentTypePack<Ts> && ...) && (!Component<Rs> && ...))
class Manager<TypePack<Ts...>, TypePack<Qs...>, TypePack<Rs...>> {
    static_assert(IsUniquePackTypes<TypePack<Rs...>>,
                  "Each resource type can only be given to a manager once");
    static_assert((detail::QueryInfo<Qs>::componentsFirst && ...),
                  "A query must take all its components before any resources");
    static_assert((BoundedPacks<typename detail::QueryInfo<Qs>::Resources, TypePack<Rs...>> && ...),
                  "A query takes a resource the manager wasn't given");
    static_assert(detail::resourceOnlyQueriesFirst<Qs...>(),
                  "Resource only queries must be listed before queries that take components");

    // True when Table appears exactly once, so a handle to it unambiguously names one table
    template <typename Table>
    static constexpr bool OwnsTable = (std::is_same_v<Table, Ts> + ... + 0) == 1;

   public:
    Manager(Rs&... rs) : tables(), resources(rs...) {}

    /**
     * @brief Runs every query in the order given, each one finishing over every table before the
     * next starts. Resource only queries run once, the rest once per matching entity
     */
    void execute() {
        // Should add some level of parallelization later
        (run_query(Qs{}), ...);
    }

    /**
     * @brief Adds an entity to the one table whose components are exactly Cs, in any order.
     * Doesn't compile if no table, or more than one table, has exactly those components.
     *
     * @return EntityHandle templated to the relevant table
     */
    template <Component... Cs>
        requires HasOneMatchingTable<TypePack<std::remove_cvref_t<Cs>...>, Ts...>
    auto push_entity(Cs&&... cs) {
        constexpr std::size_t index =
            detail::matchingTableIndex<TypePack<std::remove_cvref_t<Cs>...>, Ts...>();
        return std::get<index>(tables).pushBack(std::forward<Cs>(cs)...);
    }

    /**
     * @brief Removes the entity a handle refers to from its table. Doesn't compile unless the
     * handle's table type appears exactly once in this manager.
     *
     * @return true if the entity was erased, false if the handle was stale (already erased)
     */
    template <typename Table>
        requires OwnsTable<Table>
    bool erase_entity(EntityHandle<Table> entity_handle) {
        return std::get<Table>(tables).erase(entity_handle);
    }

    /**
     * @brief True if the handle's entity is still alive, false once it has been erased
     */
    template <typename Table>
        requires OwnsTable<Table>
    [[nodiscard]] bool is_valid(EntityHandle<Table> entity_handle) const {
        return std::get<Table>(tables).isValid(entity_handle);
    }

    /**
     * @brief One component of the handle's entity, e.g. manager.get<Pos>(handle). Doesn't compile
     * if the handle's table has no C. The handle must be valid (asserted), check is_valid first if
     * it might not be. The reference is invalidated by the next push_entity or erase_entity
     */
    template <Component C, typename Table>
        requires OwnsTable<Table> && OneOfPack<C, typename Table::ComponentTypePack>
    [[nodiscard]] C& get(EntityHandle<Table> entity_handle) {
        return std::get<Table>(tables).template get<C>(entity_handle);
    }

    template <Component C, typename Table>
        requires OwnsTable<Table> && OneOfPack<C, typename Table::ComponentTypePack>
    [[nodiscard]] const C& get(EntityHandle<Table> entity_handle) const {
        return std::get<Table>(tables).template get<C>(entity_handle);
    }

   private:
    /**
     * @brief Runs one query: once if it only takes resources, else over every table holding its
     * components
     */
    template <typename Query>
    void run_query(Query query) {
        using Info = detail::QueryInfo<Query>;
        if constexpr (Info::resourceOnly) {
            std::apply(query, resources_for(typename Info::Resources{}));
        } else {
            std::apply([&](auto&... table) { (run_query_on(query, table), ...); }, tables);
        }
    }

    template <typename Query, typename Table>
    void run_query_on(Query& query, Table& table) {
        using Info = detail::QueryInfo<Query>;
        if constexpr (BoundedPacks<typename Info::Components, typename Table::ComponentTypePack>) {
            if constexpr (Info::isLane) {
                run_lanes(query, table);
            } else {
                run_per_entity(query, table);
            }
        }
    }

    /**
     * @brief Calls a lambda query once for each entity in the table
     */
    template <typename Query, typename Table>
    void run_per_entity(Query& query, Table& table) {
        using Info = detail::QueryInfo<Query>;
        auto query_resources = resources_for(typename Info::Resources{});

        // Components come first in the query's parameters, so resources go on the end.
        // Unpacks both tuples in place rather than tuple_cat, which would copy components
        // when given a tuple of values (for_each checks the view's value type too)
        std::ranges::for_each(
            table.template columns<typename Info::Components>(), [&](auto&& tuple) {
                std::apply(
                    [&](auto&&... components) {
                        std::apply(
                            [&](auto&... rs) {
                                query(std::forward<decltype(components)>(components)..., rs...);
                            },
                            query_resources);
                    },
                    std::forward<decltype(tuple)>(tuple));
            });
    }

    /**
     * @brief Calls a lane query with full width lanes over as much of the table as fits, then one
     * entity at a time with scalar lanes for the rest
     */
    template <typename Query, typename Table>
    void run_lanes(Query& query, Table& table) {
        constexpr std::size_t width = detail::LaneSignature<Query, simd_traits::Set>::width;
        const std::size_t size = table.size();

        std::size_t i{};
        for (; i + width <= size; i += width) {
            run_lanes_at<simd_traits::Set>(query, table, i);
        }
        for (; i < size; ++i) {
            run_lanes_at<simd_traits::Scalar>(query, table, i);
        }
    }

    /**
     * @brief Loads the query's lanes starting at row index, calls it, then stores back the lanes
     * it took by non const reference
     */
    template <typename S, typename Query, typename Table>
    void run_lanes_at(Query& query, Table& table, std::size_t index) {
        using Signature = detail::LaneSignature<Query, S>;

        [&]<typename... Params, typename... Rq>(TypePack<Params...>, TypePack<Rq...>) {
            std::tuple<std::remove_cvref_t<Params>...> lanes{std::remove_cvref_t<Params>{
                column_at<typename std::remove_cvref_t<Params>::ComponentType>(table, index)}...};

            std::apply(
                [&](auto&... ls) { query.template execute<S>(ls..., std::get<Rq&>(resources)...); },
                lanes);

            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (store_if_written<Params>(std::get<I>(lanes), table, index), ...);
            }(std::index_sequence_for<Params...>{});
        }(typename Signature::LanesParams{}, typename Signature::Resources{});
    }

    template <typename Param, typename L, typename Table>
    static void store_if_written(const L& lanes, Table& table, std::size_t index) {
        if constexpr (detail::WritesBack<Param>) {
            lanes.store(column_at<typename L::ComponentType>(table, index));
        }
    }

    template <typename C, typename Table>
    static C* column_at(Table& table, std::size_t index) {
        return table.template column<C>().data() + index;
    }

    /**
     * @brief References to the resources a query asked for, in the order it asked for them
     */
    template <typename... Rq>
    std::tuple<Rq&...> resources_for(TypePack<Rq...>) {
        return {std::get<Rq&>(resources)...};
    }

    std::tuple<Ts...> tables;
    std::tuple<Rs&...> resources;  // The manager does not own resources
};

}  // namespace compecs