#pragma once

#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/utils/packs.hpp"
#include "ecs/utils/table_match.hpp"

namespace compecs {

template <typename TablesPack>
class Commands {
    static_assert(false, "Commands takes its tables as a TypePack, e.g. Commands<TypePack<A, B>>");
};

// How queries add and erase entities. Each request goes onto the right table's queue, which the
// manager applies at the end of the stage: changing a table straight away could move the very
// components a query is iterating over. A query gets the manager's own by taking
// Commands<TypePack<Ts...>>& with the manager's tables, so alias it alongside them, e.g.
// using Commands = compecs::Commands<Tables>
template <typename... Ts>
class Commands<TypePack<Ts...>> {
   public:
    explicit Commands(std::tuple<Ts...>& tables) : tables{tables} {}

    /**
     * @brief Queues an entity for the one table whose components are exactly Cs, in any order.
     * Doesn't compile if no table, or more than one table, has exactly those components.
     *
     * @return Its handle, valid once the stage ends and it's added
     */
    template <Component... Cs>
        requires HasOneMatchingTable<TypePack<std::remove_cvref_t<Cs>...>, Ts...>
    auto push_entity(Cs&&... cs) {
        constexpr std::size_t index =
            detail::matching_table_index<TypePack<std::remove_cvref_t<Cs>...>, Ts...>();
        return std::get<index>(tables).queue_push(std::forward<Cs>(cs)...);
    }

    /**
     * @brief Queues the handle's entity to be erased at the end of the stage, after the stage's
     * additions, so it can be one queued this stage. A handle stale by then is ignored
     */
    template <typename Table>
        requires OneOfTables<Table, Ts...>
    void erase_entity(EntityHandle<Table> handle) {
        std::get<detail::table_index<Table, Ts...>()>(tables).queue_erase(handle);
    }

    // Queues an entity a query was given to be erased, the same as with its handle.
    // Forced inline so a table index known at the call site folds the dispatch away: each arm
    // inlines a push_back, which left on its own is too big for clang to inline
    [[gnu::always_inline]] void erase_entity(Entity entity) {
        [&]<std::size_t... I> [[gnu::always_inline]] (std::index_sequence<I...>) {
            ((entity.table == I ? erase_from<I>(entity) : void()), ...);
        }(std::index_sequence_for<Ts...>{});
    }

   private:
    template <std::size_t I>
    [[gnu::always_inline]] void erase_from(const Entity& entity) {
        using Table = std::tuple_element_t<I, std::tuple<Ts...>>;
        std::get<I>(tables).queue_erase(EntityHandle<Table>{entity.id, entity.validity_id});
    }

    std::tuple<Ts...>& tables;
};

}  // namespace compecs
