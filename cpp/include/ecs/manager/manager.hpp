#pragma once
#include <algorithm>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>

#include "ecs/archetype/archetype.hpp"
#include "ecs/commands/commands.hpp"
#include "ecs/components/component.hpp"
#include "ecs/lookup/lookup.hpp"
#include "ecs/query/query.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"
#include "ecs/utils/table_match.hpp"

namespace compecs {
template <typename T>
concept TableQueryable = requires(T t) {
    T::RelevantTablesComponents;
    t.get_table();
};

template <typename T>
concept HasComponentTypePack = requires { typename std::remove_cvref_t<T>::ComponentTypePack; };

template <typename T, typename Q, typename R>
class Manager {
    static_assert(false, "Improper instantiation of manager");
};

// Tables, Queries & Resources, Resources cannot be components. Queries are listed as Stages, e.g.
// TypePack<Stage<Spawn>, Stage<Move, Draw>>, or plainly as one stage. Any query can take the
// manager's own Commands as a resource to add and erase entities, applied at the end of the stage,
// and its own Lookup to read entities other than the one it's visiting
template <typename... Ts, typename... Qs, typename... Rs>
    requires((HasComponentTypePack<Ts> && ...) && (!Component<Rs> && ...))
class Manager<TypePack<Ts...>, TypePack<Qs...>, TypePack<Rs...>> {
   public:
    // What queries take to add and erase entities
    using CommandsType = Commands<TypePack<Ts...>>;
    // What queries take to read other entities
    using LookupType = Lookup<TypePack<Ts...>>;

   private:
    using Stages = typename detail::AsStages<Qs...>::type;
    using Queries = typename detail::FlattenStages<Stages>::type;

    static_assert(IsUniquePackTypes<TypePack<Rs...>>,
                  "Each resource type can only be given to a manager once");
    static_assert(!OneOfPack<CommandsType, TypePack<Rs...>>,
                  "The manager makes its own Commands, don't give it one as a resource");
    static_assert(!OneOfPack<LookupType, TypePack<Rs...>>,
                  "The manager makes its own Lookup, don't give it one as a resource");
    static_assert(detail::all_components_first(Queries{}),
                  "A query takes its components, then the Entity if it wants it, then resources");
    static_assert(
        detail::all_resources_available<TypePack<Rs..., CommandsType, LookupType>>(Queries{}),
        "A query takes a resource the manager wasn't given");
    static_assert(detail::each_stage_resource_only_first(Stages{}),
                  "Within a stage, resource only queries must be listed before queries that take "
                  "components");

    // True when Table appears exactly once, so a handle to it unambiguously names one table
    template <typename Table>
    static constexpr bool OwnsTable = OneOfTables<Table, Ts...>;

   public:
    Manager(Rs&... rs) : tables(), resources(rs...), commands(tables), lookup(tables) {}

    // Commands and Lookup refer to this manager's own tables, so a copy would use the original's
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;

    /**
     * @brief Runs every stage in order, and each stage's queries in order, each query finishing
     * over every table before the next starts. Resource only queries run once, the rest once per
     * matching entity. Entities queued through Commands are applied at the end of each stage
     */
    void execute() { run_stages(Stages{}); }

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
            detail::matching_table_index<TypePack<std::remove_cvref_t<Cs>...>, Ts...>();
        return std::get<index>(tables).push_back(std::forward<Cs>(cs)...);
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
        return std::get<Table>(tables).is_valid(entity_handle);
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
    template <typename... Ss>
    void run_stages(TypePack<Ss...>) {
        (run_stage(Ss{}), ...);
    }

    template <typename... StageQs>
    void run_stage(Stage<StageQs...>) {
        // Should add some level of parallelization later, within a stage
        (run_query(StageQs{}), ...);
        std::apply([](auto&... table) { (table.apply_queued(), ...); }, tables);
    }

    /**
     * @brief Runs one query: once if it only takes resources, else over every table holding its
     * components and Required, and none of its Excluded
     */
    template <typename Query>
    void run_query(Query query) {
        using Info = detail::QueryInfo<Query>;
        if constexpr (Info::resource_only) {
            std::apply(query, resources_for(typename Info::Resources{}));
        } else {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (run_query_on<I>(query, std::get<I>(tables)), ...);
            }(std::index_sequence_for<Ts...>{});
        }
    }

    // TableIndex is the table's position in the manager, which an Entity records
    template <std::size_t TableIndex, typename Query, typename Table>
    void run_query_on(Query& query, Table& table) {
        using Info = detail::QueryInfo<Query>;
        using TableComponents = typename Table::ComponentTypePack;
        if constexpr (BoundedPacks<typename Info::RequiredComponents, TableComponents> &&
                      !IsIntersecting<typename Info::ExcludedComponents, TableComponents>) {
            if constexpr (Info::is_lane) {
                run_lanes(query, table);
            } else if constexpr (Info::takes_entity) {
                run_per_entity_with_entity<TableIndex>(query, table);
            } else {
                run_per_entity(query, table);
            }
        }
    }

    /**
     * @brief Calls a lambda query once for each entity in the table, giving it the Entity it's
     * visiting between its components and resources
     */
    template <std::size_t TableIndex, typename Query, typename Table>
    void run_per_entity_with_entity(Query& query, Table& table) {
        using Info = detail::QueryInfo<Query>;
        auto query_resources = resources_for(typename Info::Resources{});

        [&]<typename... Cs>(TypePack<Cs...>) {
            for (std::size_t i{}; i < table.size(); ++i) {
                const auto handle = table.handle_at(i);
                const Entity entity{TableIndex, handle.id, handle.validity_id};
                std::apply(
                    [&](auto&... rs) { query(table.template column<Cs>()[i]..., entity, rs...); },
                    query_resources);
            }
        }(typename Info::Components{});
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

            // S is deduced from the lanes
            std::apply([&](auto&... ls) { query(ls..., resource<Rq>()...); }, lanes);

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
        return {resource<Rq>()...};
    }

    // One resource, the manager's own Commands or Lookup, or one it was given
    template <typename R>
    R& resource() {
        if constexpr (std::is_same_v<R, CommandsType>) {
            return commands;
        } else if constexpr (std::is_same_v<R, LookupType>) {
            return lookup;
        } else {
            return std::get<R&>(resources);
        }
    }

    std::tuple<Ts...> tables;
    std::tuple<Rs&...> resources;  // The manager does not own resources
    CommandsType commands;         // Queues onto tables, so declared after them
    LookupType lookup;             // Reads tables, so declared after them
};

}  // namespace compecs