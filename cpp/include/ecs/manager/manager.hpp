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
   public:
    Manager(Rs&... rs) : tables(), resources(rs...) {}

    /**
     * @brief Goes through every table and executes queries
     */
    void execute() {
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
        requires((std::is_same_v<Table, Ts> + ...) == 1)
    bool erase_entity(EntityHandle<Table> entity_handle) {
        return std::get<Table>(tables).erase(entity_handle);
    }

   private:
    /**
     * @brief For a given table execute relevant queries on it
     *
     */
    template <typename T>
        requires HasComponentTypePack<T>
    void execute_table(T& table) {
        // Executes query for range between start and non inclusive end
        auto execute_query = []<typename Table, typename Query>(Table& table, Query query,
                                                                size_t start, size_t end) {
            using DecayedArgPack = typename FunctionInfo<Query>::DecayedArgPack;
            using Components = PackFilter<IsComponent, DecayedArgPack>::Result;
            using Resources = PackFilter<IsNotComponent, DecayedArgPack>::Result;

            if constexpr (BoundedPacks<typename FunctionInfo<Query>::DecayedArgPack,
                                       typename Table::ComponentTypePack>) {
                // execute the function else no-op
                auto zipped =
                    table.template columns<typename FunctionInfo<Query>::DecayedArgPack>() |
                    std::views::drop(start) | std::views::take(end - start);

                std::ranges::for_each(zipped, [&](auto&& tuple) {
                    std::apply(query, std::forward<decltype(tuple)>(tuple));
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

    std::tuple<Ts...> tables;
    std::tuple<Rs&...> resources;  // The manager does not own resources
};

}  // namespace compecs