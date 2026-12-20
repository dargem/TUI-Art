#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <new>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <vector>

#include "ecs/components/component.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/aligned_allocator.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

using ID = uint32_t;

// Validity ID every new slot starts at. Never 0, so a default constructed handle, whose validity_id
// is 0, can't match a live entity and works as a null handle
inline constexpr ID FIRST_VALIDITY_ID = 1;

// Alignment of a component column's storage. Enough for a full width SIMD load from the start of
// the column, and it keeps each column on its own cache lines
template <typename C>
inline constexpr std::size_t COLUMN_ALIGNMENT =
    std::max({simd_traits::Set::bytes, std::hardware_destructive_interference_size, alignof(C)});

// Storage for one component type of an archetype table
template <typename C>
using Column = std::vector<C, AlignedAllocator<C, COLUMN_ALIGNMENT<C>>>;

// Returned by ArchetypeTable::push_back to refer to one entity. It goes stale once that entity is
// erased, even if a later push_back reuses the same ID, so a stale handle can't touch the new entity.
// A default constructed handle is null, it's never valid
template <typename T>  // Where T is table's type
struct EntityHandle {
    using TableType = T;
    ID id{};
    ID validity_id{};

    bool operator==(const EntityHandle&) const = default;
};

// An entity in any of a manager's tables, its handle with the table's index in place of its type.
// What a query is given when it takes an Entity parameter, for e.g. Commands::erase_entity. A default
// constructed Entity is null, it's never valid
struct Entity {
    std::size_t table{};
    ID id{};
    ID validity_id{};

    bool operator==(const Entity&) const = default;
};

// Used to hold archetypes (component groupings)
template <Component... Cs>
    requires IsUniquePackTypes<TypePack<Cs...>>
class ArchetypeTable {
   public:
    using ComponentTypePack = TypePack<Cs...>;

    // Add the components of an entity into the archetype table. Requirements statement ensures that
    // there must be one component passed in for each of the archetype table's components
    template <typename... Args>
        requires(Component<Args> && ...) &&
                IsPermutationPacks<TypePack<Cs...>, TypePack<std::remove_cvref_t<Args>...>>
    [[nodiscard]] EntityHandle<ArchetypeTable<Cs...>> push_back(Args&&... components) {
        assert(!has_queued() && "Apply queued changes before adding directly, they've reserved IDs");
        const ID id = get_free_slot();
        const EntityHandle<ArchetypeTable<Cs...>> handle{id, metadata[data_indices[id]].validity_id};

        auto push_column = [&](auto&& component) {
            using C = std::remove_cvref_t<decltype(component)>;
            std::get<Column<C>>(data).push_back(std::forward<decltype(component)>(component));
        };
        (push_column(std::forward<Args>(components)), ...);

        return handle;
    }

    // True if the handle's entity is still in the table, false once it has been erased
    [[nodiscard]] bool is_valid(EntityHandle<ArchetypeTable<Cs...>> handle) const {
        if (handle.id >= data_indices.size()) {
            return false;
        }
        const ID data_id = data_indices[handle.id];
        return data_id < size() && metadata[data_id].validity_id == handle.validity_id;
    }

    // Remove an entity, does a swap and pop. Returns false and changes nothing if the handle is
    // stale, ie its entity was already erased (even if the ID has since been reused)
    bool erase(EntityHandle<ArchetypeTable<Cs...>> handle) {
        assert(!has_queued() &&
               "Apply queued changes before erasing directly, they've reserved IDs");
        return erase_now(handle);
    }

    /**
     * @brief Queues an entity to be added by apply_queued, safe while the columns are being iterated
     * as it doesn't touch them. Its ID is reserved now, so the handle is returned straight away,
     * but it isn't valid until applied
     */
    template <typename... Args>
        requires(Component<Args> && ...) &&
                IsPermutationPacks<TypePack<Cs...>, TypePack<std::remove_cvref_t<Args>...>>
    EntityHandle<ArchetypeTable<Cs...>> queue_push(Args&&... components) {
        // Queued entities land after the live ones in the order queued, and apply_queued adds them
        // before erasing anything
        const std::size_t position = size() + queued_pushes();
        ID id{};
        if (position < metadata.size()) {
            // Reuse a freed ID, which sit after the live entities in metadata
            id = metadata[position].rid;
            ++metadata[position].validity_id;
        } else {
            id = static_cast<ID>(metadata.size());
            metadata.push_back({id});
            data_indices.push_back({});
        }
        data_indices[id] = static_cast<ID>(position);

        auto queue = [&](auto&& component) {
            using C = std::remove_cvref_t<decltype(component)>;
            std::get<Column<C>>(queued).push_back(std::forward<decltype(component)>(component));
        };
        (queue(std::forward<Args>(components)), ...);

        return {id, metadata[position].validity_id};
    }

    // Queues the handle's entity to be erased by apply_queued. It may be one queued this batch, and
    // a handle stale by the time it's applied is ignored
    void queue_erase(EntityHandle<ArchetypeTable<Cs...>> handle) {
        queued_erasures.push_back(handle);
    }

    // True if anything is waiting for apply_queued
    [[nodiscard]] bool has_queued() const { return queued_pushes() != 0 || !queued_erasures.empty(); }

    // Adds the queued entities then erases the queued erasures. Never call while iterating columns
    void apply_queued() {
        std::apply(
            [&](auto&... columns) {
                std::apply(
                    [&](auto&... queued_columns) {
                        (columns.insert(columns.end(),
                                        std::make_move_iterator(queued_columns.begin()),
                                        std::make_move_iterator(queued_columns.end())),
                         ...);
                        (queued_columns.clear(), ...);
                    },
                    queued);
            },
            data);

        for (const auto handle : queued_erasures) {
            erase_now(handle);
        }
        queued_erasures.clear();
    }

    // The handle of the entity whose components are at index in every column
    [[nodiscard]] EntityHandle<ArchetypeTable<Cs...>> handle_at(std::size_t index) const {
        assert(index < size() && "handle_at index out of range");
        return {metadata[index].rid, metadata[index].validity_id};
    }

    // One component of the handle's entity. The handle must be valid. The reference is invalidated
    // by the next push_back (the column may reallocate) or erase (another entity may move into it)
    template <Component C>
        requires OneOfPack<C, TypePack<Cs...>>
    [[nodiscard]] C& get(EntityHandle<ArchetypeTable<Cs...>> handle) {
        assert(is_valid(handle) && "get called with a stale handle");
        return std::get<Column<C>>(data)[data_indices[handle.id]];
    }

    template <Component C>
        requires OneOfPack<C, TypePack<Cs...>>
    [[nodiscard]] const C& get(EntityHandle<ArchetypeTable<Cs...>> handle) const {
        assert(is_valid(handle) && "get called with a stale handle");
        return std::get<Column<C>>(data)[data_indices[handle.id]];
    }

    // get an unordered vector of a specific component type
    template <Component C>
        requires OneOfPack<C, TypePack<Cs...>>
    Column<C>& column() {
        return std::get<Column<C>>(data);
    }

    // get a zipped view of multiple components
    template <Component... Csearch>
        requires IsUniquePackTypes<TypePack<Csearch...>> &&
                 BoundedPacks<TypePack<Csearch...>, TypePack<Cs...>>
    auto columns() {
        return std::views::zip(std::get<Column<Csearch>>(data)...);
    }

    // get a zipped view of the components listed in a TypePack, e.g. columns<TypePack<A, B>>().
    // Uses the soft check so columns<A>() still picks the overload above instead of erroring here
    template <typename Pack>
        requires IsTypePackSoft<Pack>
    auto columns() {
        return [this]<typename... CSearch>(TypePack<CSearch...>) {
            return this->template columns<CSearch...>();
        }(Pack{});
    }

    size_t size() const { return std::get<0>(data).size(); }

    // Entities queued to be added, not yet in size()
    size_t queued_pushes() const { return std::get<0>(queued).size(); }

   private:
    // erase without the check for queued changes, which apply_queued erases in the middle of.
    // Returns false and changes nothing if the handle is stale
    bool erase_now(EntityHandle<ArchetypeTable<Cs...>> handle) {
        if (!is_valid(handle)) {
            return false;
        }

        // Get relevant info
        const ID entity_id = handle.id;
        const ID data_id = data_indices[entity_id];
        const ID last_data_id = size() - 1;
        const ID last_id = metadata[last_data_id].rid;
        // Update validity ID
        ++metadata[data_id].validity_id;

        // Overwrite the object with object at the end, then pop it
        auto swap_pop = [](auto& vec, size_t index) {
            assert(index < vec.size());
            if (index != vec.size() - 1) {
                // skip when erasing the last element, it would be a self move
                vec[index] = std::move(vec.back());
            }
            vec.pop_back();
        };

        // For each component (each nested in a vector) pop and swap it with the last component
        std::apply([&, data_id](auto&... vecs) { (swap_pop(vecs, data_id), ...); }, data);
        // Then realign the data indices and metadata
        std::swap(metadata[data_id], metadata[last_data_id]);
        std::swap(data_indices[entity_id], data_indices[last_id]);
        return true;
    }

    /**
     * @brief Makes a free slot returning an ID for use.
     *
     * @return ID
     */
    inline ID get_free_slot() {
        const ID id = get_free_id();
        data_indices[id] = size();
        return id;
    }

    inline ID get_free_id() {
        // Available from the free list
        if (metadata.size() > size()) {
            ++metadata[size()].validity_id;
            return metadata[size()].rid;
        }

        // ID needs creation
        const ID new_id = size();
        metadata.push_back({new_id});
        data_indices.push_back(new_id);
        return new_id;
    }

    struct Metadata {
        // The reverse ID allowing retrieval of ID of the object from data vector
        ID rid{};
        // An identifier that is changed when object is erased, ensures a handle is still valid
        ID validity_id{FIRST_VALIDITY_ID};
    };

    // sparse set keying ID's to the dense vectors's index (component data)
    std::vector<ID> data_indices;

    // maps an index in data back to the id
    std::vector<Metadata> metadata;

    // tuple of dense vectors, where each vector holds a component type, SOA style
    std::tuple<Column<Cs>...> data;

    // Components of queued entities, laid out like data so applying appends each column
    std::tuple<Column<Cs>...> queued;

    // Handles queued to be erased once the queued entities are added
    std::vector<EntityHandle<ArchetypeTable<Cs...>>> queued_erasures;
};

}  // namespace compecs