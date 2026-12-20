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

// Alignment of a component column's storage. Enough for a full width SIMD load from the start of
// the column, and it keeps each column on its own cache lines
template <typename C>
inline constexpr std::size_t COLUMN_ALIGNMENT =
    std::max({simd_traits::Set::bytes, std::hardware_destructive_interference_size, alignof(C)});

// Storage for one component type of an archetype table
template <typename C>
using Column = std::vector<C, AlignedAllocator<C, COLUMN_ALIGNMENT<C>>>;

// Returned by ArchetypeTable::pushBack to refer to one entity. It goes stale once that entity is
// erased, even if a later pushBack reuses the same ID, so a stale handle can't touch the new entity
template <typename T>  // Where T is table's type
struct EntityHandle {
    using TableType = T;
    ID id{};
    ID validityID{};

    bool operator==(const EntityHandle&) const = default;
};

// An entity in any of a manager's tables, its handle with the table's index in place of its type.
// What a query is given when it takes an Entity parameter, for e.g. Commands::erase_entity
struct Entity {
    std::size_t table{};
    ID id{};
    ID validityID{};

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
    [[nodiscard]] EntityHandle<ArchetypeTable<Cs...>> pushBack(Args&&... components) {
        assert(!hasQueued() && "Apply queued changes before adding directly, they've reserved IDs");
        const ID id = getFreeSlot();
        const EntityHandle<ArchetypeTable<Cs...>> handle{id, metadata[dataIndices[id]].validityID};

        auto pushBack = [&](auto&& component) {
            using C = std::remove_cvref_t<decltype(component)>;
            std::get<Column<C>>(data).push_back(std::forward<decltype(component)>(component));
        };
        (pushBack(std::forward<Args>(components)), ...);

        return handle;
    }

    // True if the handle's entity is still in the table, false once it has been erased
    [[nodiscard]] bool isValid(EntityHandle<ArchetypeTable<Cs...>> handle) const {
        if (handle.id >= dataIndices.size()) {
            return false;
        }
        const ID dataID = dataIndices[handle.id];
        return dataID < size() && metadata[dataID].validityID == handle.validityID;
    }

    // Remove an entity, does a swap and pop. Returns false and changes nothing if the handle is
    // stale, ie its entity was already erased (even if the ID has since been reused)
    bool erase(EntityHandle<ArchetypeTable<Cs...>> handle) {
        assert(!hasQueued() &&
               "Apply queued changes before erasing directly, they've reserved IDs");
        return eraseNow(handle);
    }

    /**
     * @brief Queues an entity to be added by applyQueued, safe while the columns are being iterated
     * as it doesn't touch them. Its ID is reserved now, so the handle is returned straight away,
     * but it isn't valid until applied
     */
    template <typename... Args>
        requires(Component<Args> && ...) &&
                IsPermutationPacks<TypePack<Cs...>, TypePack<std::remove_cvref_t<Args>...>>
    EntityHandle<ArchetypeTable<Cs...>> queuePush(Args&&... components) {
        // Queued entities land after the live ones in the order queued, and applyQueued adds them
        // before erasing anything
        const std::size_t position = size() + queuedPushes();
        ID id{};
        if (position < metadata.size()) {
            // Reuse a freed ID, which sit after the live entities in metadata
            id = metadata[position].rid;
            ++metadata[position].validityID;
        } else {
            id = static_cast<ID>(metadata.size());
            metadata.push_back({id, {}});
            dataIndices.push_back({});
        }
        dataIndices[id] = static_cast<ID>(position);

        auto queue = [&](auto&& component) {
            using C = std::remove_cvref_t<decltype(component)>;
            std::get<Column<C>>(queued).push_back(std::forward<decltype(component)>(component));
        };
        (queue(std::forward<Args>(components)), ...);

        return {id, metadata[position].validityID};
    }

    // Queues the handle's entity to be erased by applyQueued. It may be one queued this batch, and
    // a handle stale by the time it's applied is ignored
    void queueErase(EntityHandle<ArchetypeTable<Cs...>> handle) {
        queuedErasures.push_back(handle);
    }

    // True if anything is waiting for applyQueued
    [[nodiscard]] bool hasQueued() const { return queuedPushes() != 0 || !queuedErasures.empty(); }

    // Adds the queued entities then erases the queued erasures. Never call while iterating columns
    void applyQueued() {
        std::apply(
            [&](auto&... columns) {
                std::apply(
                    [&](auto&... queuedColumns) {
                        (columns.insert(columns.end(),
                                        std::make_move_iterator(queuedColumns.begin()),
                                        std::make_move_iterator(queuedColumns.end())),
                         ...);
                        (queuedColumns.clear(), ...);
                    },
                    queued);
            },
            data);

        for (const auto handle : queuedErasures) {
            eraseNow(handle);
        }
        queuedErasures.clear();
    }

    // The handle of the entity whose components are at index in every column
    [[nodiscard]] EntityHandle<ArchetypeTable<Cs...>> handleAt(std::size_t index) const {
        assert(index < size() && "handleAt index out of range");
        return {metadata[index].rid, metadata[index].validityID};
    }

    // One component of the handle's entity. The handle must be valid. The reference is invalidated
    // by the next pushBack (the column may reallocate) or erase (another entity may move into it)
    template <Component C>
        requires OneOfPack<C, TypePack<Cs...>>
    [[nodiscard]] C& get(EntityHandle<ArchetypeTable<Cs...>> handle) {
        assert(isValid(handle) && "get called with a stale handle");
        return std::get<Column<C>>(data)[dataIndices[handle.id]];
    }

    template <Component C>
        requires OneOfPack<C, TypePack<Cs...>>
    [[nodiscard]] const C& get(EntityHandle<ArchetypeTable<Cs...>> handle) const {
        assert(isValid(handle) && "get called with a stale handle");
        return std::get<Column<C>>(data)[dataIndices[handle.id]];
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
    size_t queuedPushes() const { return std::get<0>(queued).size(); }

   private:
    // erase without the check for queued changes, which applyQueued erases in the middle of.
    // Returns false and changes nothing if the handle is stale
    bool eraseNow(EntityHandle<ArchetypeTable<Cs...>> handle) {
        if (!isValid(handle)) {
            return false;
        }

        // Get relevant info
        const ID entityID = handle.id;
        const ID dataID = dataIndices[entityID];
        const ID lastDataID = size() - 1;
        const ID lastID = metadata[lastDataID].rid;
        // Update validity ID
        ++metadata[dataID].validityID;

        // Overwrite the object with object at the end, then pop it
        auto swapPop = [](auto& vec, size_t index) {
            assert(index < vec.size());
            if (index != vec.size() - 1) {
                // skip when erasing the last element, it would be a self move
                vec[index] = std::move(vec.back());
            }
            vec.pop_back();
        };

        // For each component (each nested in a vector) pop and swap it with the last component
        std::apply([&, dataID](auto&... vecs) { (swapPop(vecs, dataID), ...); }, data);
        // Then realign the data indices and metadata
        std::swap(metadata[dataID], metadata[lastDataID]);
        std::swap(dataIndices[entityID], dataIndices[lastID]);
        return true;
    }

    /**
     * @brief Makes a free slot returning an ID for use.
     *
     * @return ID
     */
    inline ID getFreeSlot() {
        const ID id = getFreeID();
        dataIndices[id] = size();
        return id;
    }

    inline ID getFreeID() {
        // Available from the free list
        if (metadata.size() > size()) {
            ++metadata[size()].validityID;
            return metadata[size()].rid;
        }

        // ID needs creation
        const ID newID = size();
        metadata.push_back({newID, {}});
        dataIndices.push_back(newID);
        return newID;
    }

    struct Metadata {
        // The reverse ID allowing retrieval of ID of the object from data vector
        ID rid{};
        // An identifier that is changed when object is erased, ensures a handle is still valid
        ID validityID{};
    };

    // sparse set keying ID's to the dense vectors's index (component data)
    std::vector<ID> dataIndices;

    // maps an index in data back to the id
    std::vector<Metadata> metadata;

    // tuple of dense vectors, where each vector holds a component type, SOA style
    std::tuple<Column<Cs>...> data;

    // Components of queued entities, laid out like data so applying appends each column
    std::tuple<Column<Cs>...> queued;

    // Handles queued to be erased once the queued entities are added
    std::vector<EntityHandle<ArchetypeTable<Cs...>>> queuedErasures;
};

}  // namespace compecs