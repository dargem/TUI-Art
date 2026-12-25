#pragma once

#include <cassert>
#include <cstddef>
#include <tuple>
#include <utility>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"
#include "ecs/utils/table_match.hpp"

namespace compecs {

template <typename TablesPack>
class Lookup {
    static_assert(false, "Lookup takes its tables as a TypePack, e.g. Lookup<TypePack<A, B>>");
};

// Used to allow queries to read other entities. A query gets the lookup by taking a
// Lookup<TypePack<Ts..>>& with the manager's own tables. In practice alias it by using
// e.g. using Lookup = compecs::Lookup<Tables>. It gets the component but it is readonly.
// A lane query writes its lanes back only after its operator() returns, so reading an
// entity in the batch being run gives its values from before that batch.
template <typename... Ts>
class Lookup<TypePack<Ts...>> {
   public:
    explicit Lookup(const std::tuple<Ts...>& tables) : tables{tables} {}

    /**
     * @brief True if the handle's entity is still alive. False once erased, and for those queued
     * through Commands this stage, until the stage ends and it's added
     */
    template <typename Table>
        requires OneOfTables<Table, Ts...>
    [[nodiscard]] bool is_valid(EntityHandle<Table> handle) const {
        return table<Table>().is_valid(handle);
    }

    /**
     * @brief True if the entity is still alive. False once erased, and for those queued
     * through Commands this stage, until the stage ends and it's added
     */
    [[nodiscard, gnu::always_inline]] bool is_valid(Entity entity) const {
        bool valid{};
        visit(entity, [&]<std::size_t I> [[gnu::always_inline]] () {
            valid = std::get<I>(tables).is_valid(handle_of<I>(entity));
        });
        return valid;
    }

    /**
     * @brief One component of the handle's entity, e.g. lookup.get<Pos>(handle). Doesn't compile
     * if the handle's table has no C. The handle must be valid (asserted), check is_valid first if
     * it might not be
     */
    template <Component C, typename Table>
        requires OneOfTables<Table, Ts...> && OneOfPack<C, typename Table::ComponentTypePack>
    [[nodiscard]] const C& get(EntityHandle<Table> handle) const {
        return table<Table>().template get<C>(handle);
    }

    /**
     * @brief One component of an Entity, e.g. lookup.get<Pos>(entity). Which table it's in is only
     * known at runtime, so this compiles if any table has C, and asserts the entity's table does.
     * The entity must be valid (asserted)
     */
    template <Component C>
        requires(OneOfPack<C, typename Ts::ComponentTypePack> || ...)
    [[nodiscard, gnu::always_inline]] const C& get(Entity entity) const {
        const C* found{};
        visit(entity, [&]<std::size_t I> [[gnu::always_inline]] () {
            using Table = std::tuple_element_t<I, std::tuple<Ts...>>;
            if constexpr (OneOfPack<C, typename Table::ComponentTypePack>) {
                found = &std::get<I>(tables).template get<C>(handle_of<I>(entity));
            }
        });
        assert(found && "get called with an Entity whose table doesn't hold that component");
        return *found;
    }

   private:
    template <typename Table>
    const Table& table() const {
        return std::get<detail::table_index<Table, Ts...>()>(tables);
    }

    // Calls f.template operator()<I>() with the entity's table index, if it names one of the tables.
    // Forced inline, along with the lambdas given to it, so a table index known at the call site
    // folds the dispatch away. Clang otherwise leaves it as a call that walks every comparison
    template <typename F>
    [[gnu::always_inline]] static void visit(const Entity& entity, F&& f) {
        // In the future possibly compare with jump table, indirect call maybe worse as can't inline
        // but its random access, how many table needed until jump is better? Maybe consider
        // choosing between visit strategies at compile time?
        [&]<std::size_t... I> [[gnu::always_inline]] (std::index_sequence<I...>) {
            ((entity.table == I ? f.template operator()<I>() : void()), ...);
        }(std::index_sequence_for<Ts...>{});
    }

    template <std::size_t I>
    static auto handle_of(const Entity& entity) {
        using Table = std::tuple_element_t<I, std::tuple<Ts...>>;
        return EntityHandle<Table>{entity.id, entity.validity_id};
    }

    const std::tuple<Ts...>& tables;
};

}  // namespace compecs
