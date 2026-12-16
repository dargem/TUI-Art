#pragma once
#include <algorithm>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/lambda_traits.hpp"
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

// Splits a query's parameters into components (read from tables) and resources (given to the
// manager), e.g. [](Pos&, const Vel&, Clock&) has components <Pos, Vel> and resources <Clock>
template <typename Query>
struct QueryInfo {
    using ArgPack = typename FunctionInfo<Query>::DecayedArgPack;
    using Components = PackFilter<IsComponent, ArgPack>::Result;
    using Resources = PackFilter<IsNotComponent, ArgPack>::Result;

    // Every component parameter comes before every resource parameter, i.e. putting the split
    // back together in that order gives the original parameter list
    static constexpr bool componentsFirst =
        std::is_same_v<ArgPack, typename PackConcat<Components, Resources>::type>;

    // Touches no tables, so it runs once per execute rather than once per entity
    static constexpr bool resourceOnly = std::is_same_v<Components, TypePack<>>;
};

// True when no resource only query comes after a query that takes components
template <typename... Qs>
consteval bool resourceOnlyQueriesFirst() {
    // Trailing false so the array isn't empty when there are no queries
    constexpr bool resourceOnly[]{QueryInfo<Qs>::resourceOnly..., false};
    bool seenComponentQuery{};
    for (bool isResourceOnly : resourceOnly) {
        if (isResourceOnly && seenComponentQuery) {
            return false;
        }
        seenComponentQuery = seenComponentQuery || !isResourceOnly;
    }
    return true;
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
     * @brief Runs resource only queries once, then goes through every table and executes the
     * queries that take components. Resource only queries are listed first, so this matches the
     * order queries were given in
     */
    void execute() {
        (execute_resource_query(Qs{}), ...);
        // Should add some level of parallelization later
        std::apply([&](auto&... table) { (execute_table(table), ...); }, tables);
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
     * @brief Calls a query that takes no components once with its resources, else no-op
     */
    template <typename Query>
    void execute_resource_query(Query query) {
        if constexpr (detail::QueryInfo<Query>::resourceOnly) {
            std::apply(query, resources_for(typename detail::QueryInfo<Query>::Resources{}));
        }
    }

    /**
     * @brief For a given table execute relevant queries on it
     *
     */
    template <typename T>
        requires HasComponentTypePack<T>
    void execute_table(T& table) {
        // Executes query for range between start and non inclusive end
        auto execute_query = [this]<typename Table, typename Query>(Table& table, Query query,
                                                                    size_t start, size_t end) {
            using Components = typename detail::QueryInfo<Query>::Components;
            using Resources = typename detail::QueryInfo<Query>::Resources;

            // Resource only queries already ran in execute, and every table would match them
            if constexpr (!detail::QueryInfo<Query>::resourceOnly &&
                          BoundedPacks<Components, typename Table::ComponentTypePack>) {
                // execute the function else no-op
                auto zipped = table.template columns<Components>() | std::views::drop(start) |
                              std::views::take(end - start);
                auto query_resources = resources_for(Resources{});

                // Components come first in the query's parameters, so resources go on the end.
                // Unpacks both tuples in place rather than tuple_cat, which would copy components
                // when given a tuple of values (for_each checks the view's value type too)
                std::ranges::for_each(zipped, [&](auto&& tuple) {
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
        };

        size_t num_elements{table.size()};
        size_t i{};
        for (; i + 16 <= num_elements; i += 16) {
            (execute_query(table, Qs{}, i, i + 16), ...);
        }

        (execute_query(table, Qs{}, i, num_elements), ...);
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