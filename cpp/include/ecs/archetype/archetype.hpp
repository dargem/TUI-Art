#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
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
inline constexpr std::size_t COLUMN_ALIGNMENT = std::max(
    {simd_traits::Set::bytes, std::hardware_destructive_interference_size, alignof(C)});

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

   private:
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
};

}  // namespace compecs