#include "ecs/lookup/lookup.hpp"

#include <type_traits>
#include <vector>

#include "ecs/archetype/archetype.hpp"
#include "ecs/commands/commands.hpp"
#include "ecs/components/component.hpp"
#include "ecs/lanes/lanes.hpp"
#include "ecs/manager/manager.hpp"
#include "ecs/query/query.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

namespace {
struct Pos : BasicComponent<Pos, float> {
    using BasicComponent::BasicComponent;
};
struct Vel : BasicComponent<Vel, float> {
    using BasicComponent::BasicComponent;
};
struct Unused {
    using component_tag = void;
};

// A child following a parent stored as an Entity, which could be in either table
struct Parent {
    using component_tag = void;
    Entity entity{};
};
// A child following a parent known to be in PosVelTable
struct ParentHandle;

using PosTable = ArchetypeTable<Pos>;
using PosVelTable = ArchetypeTable<Pos, Vel>;

struct ParentHandle {
    using component_tag = void;
    EntityHandle<PosVelTable> handle{};
};

using ChildTable = ArchetypeTable<Pos, Parent>;
using HandleChildTable = ArchetypeTable<Pos, ParentHandle>;
using Tables = TypePack<PosTable, PosVelTable, ChildTable, HandleChildTable>;
using Look = Lookup<Tables>;
using Cmds = Commands<Tables>;

// Copies the parent's position, or marks the child -1 once the parent is gone
using FollowEntity = decltype([](Pos& pos, const Parent& parent, const Look& lookup) {
    pos = lookup.is_valid(parent.entity) ? lookup.get<Pos>(parent.entity) : Pos{-1.0f};
});
using FollowHandle = decltype([](Pos& pos, const ParentHandle& parent, const Look& lookup) {
    pos = lookup.is_valid(parent.handle)
              ? Pos{lookup.get<Pos>(parent.handle) + lookup.get<Vel>(parent.handle)}
              : Pos{-1.0f};
});

struct Spawned {
    EntityHandle<PosTable> handle{};
    bool valid_while_queued{true};
};
using SpawnAndCheck = decltype([](Cmds& commands, const Look& lookup, Spawned& spawned) {
    spawned.handle = commands.push_entity(Pos{3.0f});
    spawned.valid_while_queued = lookup.is_valid(spawned.handle);
});

struct Target {
    EntityHandle<PosVelTable> handle{};
};
// Adds the target's Vel to every PosVelTable entity, a whole register at a time
struct AddTargetVel {
    template <typename S>
    static void operator()(Lanes<Pos, S>& pos, const Lanes<Vel, S>&, const Look& lookup,
                           const Target& target) {
        pos += FloatVec<S>::splat(lookup.get<Vel>(target.handle));
    }
};

// true if a Lookup can get C by this kind of handle
template <typename L, typename C, typename H>
concept CanGet = requires(const L& l, H h) { l.template get<C>(h); };
}  // namespace

TEST(Lookup, GetByEntity) {
    Manager<Tables, TypePack<FollowEntity>, TypePack<>> manager;
    const auto parent = manager.push_entity(Pos{2.0f});
    const auto parent_vel = manager.push_entity(Pos{5.0f}, Vel{});
    const auto child = manager.push_entity(Pos{}, Parent{Entity{0, parent.id, parent.validity_id}});
    const auto child_vel =
        manager.push_entity(Pos{}, Parent{Entity{1, parent_vel.id, parent_vel.validity_id}});

    manager.execute();
    EXPECT_FLOAT_EQ(manager.get<Pos>(child), 2.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(child_vel), 5.0f) << "The Entity picks its own table";
}

TEST(Lookup, GetByHandle) {
    Manager<Tables, TypePack<FollowHandle>, TypePack<>> manager;
    const auto parent = manager.push_entity(Pos{2.0f}, Vel{0.5f});
    const auto child = manager.push_entity(Pos{}, ParentHandle{parent});

    manager.execute();
    EXPECT_FLOAT_EQ(manager.get<Pos>(child), 2.5f);
}

TEST(Lookup, StaleParentIsInvalid) {
    Manager<Tables, TypePack<FollowEntity, FollowHandle>, TypePack<>> manager;
    const auto parent = manager.push_entity(Pos{2.0f}, Vel{});
    const auto child = manager.push_entity(Pos{}, Parent{Entity{1, parent.id, parent.validity_id}});
    const auto handle_child = manager.push_entity(Pos{}, ParentHandle{parent});
    manager.erase_entity(parent);
    manager.push_entity(Pos{9.0f}, Vel{});  // reuses the parent's ID

    manager.execute();
    EXPECT_FLOAT_EQ(manager.get<Pos>(child), -1.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(handle_child), -1.0f);
}

TEST(Lookup, NullAndOutOfRangeEntitiesAreInvalid) {
    std::tuple<PosTable, PosVelTable, ChildTable, HandleChildTable> tables;
    const Look lookup{tables};
    const auto handle = std::get<0>(tables).push_back(Pos{});

    EXPECT_TRUE(lookup.is_valid(Entity{0, handle.id, handle.validity_id}));
    EXPECT_FALSE(lookup.is_valid(Entity{}));
    EXPECT_FALSE(lookup.is_valid(Entity{1, handle.id, handle.validity_id})) << "Wrong table";
    EXPECT_FALSE(lookup.is_valid(Entity{4, handle.id, handle.validity_id})) << "No such table";
    EXPECT_FALSE(lookup.is_valid(EntityHandle<PosTable>{}));
}

TEST(Lookup, QueuedEntityIsInvalidUntilTheStageEnds) {
    Spawned spawned;
    Manager<Tables, TypePack<SpawnAndCheck>, TypePack<Spawned>> manager{spawned};

    manager.execute();
    EXPECT_FALSE(spawned.valid_while_queued);
    ASSERT_TRUE(manager.is_valid(spawned.handle));
    EXPECT_FLOAT_EQ(manager.get<Pos>(spawned.handle), 3.0f);
}

TEST(Lookup, LaneQueriesCanTakeIt) {
    Target target;
    Manager<Tables, TypePack<AddTargetVel>, TypePack<Target>> manager{target};
    std::vector<EntityHandle<PosVelTable>> handles;
    for (int i{}; i < 37; ++i) {  // not a multiple of any register width, so the tail runs too
        handles.push_back(manager.push_entity(Pos{static_cast<float>(i)}, Vel{0.0f}));
    }
    target.handle = manager.push_entity(Pos{100.0f}, Vel{2.0f});

    manager.execute();
    for (int i{}; i < 37; ++i) {
        EXPECT_FLOAT_EQ(manager.get<Pos>(handles[i]), static_cast<float>(i) + 2.0f);
    }
}

TEST(Lookup, GetNeedsATableWithTheComponent) {
    EXPECT_TRUE((CanGet<Look, Vel, EntityHandle<PosVelTable>>));
    EXPECT_FALSE((CanGet<Look, Vel, EntityHandle<PosTable>>)) << "That table has no Vel";
    EXPECT_TRUE((CanGet<Look, Vel, Entity>)) << "Some table has Vel, checked at runtime";
    EXPECT_FALSE((CanGet<Look, Unused, Entity>)) << "No table has Unused";
    EXPECT_FALSE((CanGet<Look, Pos, EntityHandle<ArchetypeTable<Vel>>>)) << "Not this manager's";
}

TEST(Lookup, IsAResourceTheManagerProvides) {
    using Info = detail::QueryInfo<FollowEntity>;
    EXPECT_TRUE((std::is_same_v<Info::Resources, TypePack<Look>>));
    EXPECT_TRUE((std::is_same_v<Manager<Tables, TypePack<>, TypePack<>>::LookupType, Look>));
}

}  // namespace compecs
