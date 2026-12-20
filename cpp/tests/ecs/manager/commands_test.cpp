#include "ecs/commands/commands.hpp"

#include <type_traits>
#include <vector>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/manager/manager.hpp"
#include "ecs/query/query.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

namespace {
struct Pos {
    using component_tag = void;
    float value{};
};
struct Vel {
    using component_tag = void;
    float value{};
};
struct Unused {
    using component_tag = void;
};

using PosTable = ArchetypeTable<Pos>;
using PosVelTable = ArchetypeTable<Pos, Vel>;
using Tables = TypePack<PosTable, PosVelTable>;
using Cmds = Commands<Tables>;

// What the queries below report back through
struct Counts {
    int before{};
    int after{};
};
struct Seen {
    std::vector<Entity> entities;
};
struct Target {
    EntityHandle<PosVelTable> handle{};
};
struct Spawned {
    EntityHandle<PosTable> handle{};
};

using SpawnPos = decltype([](Cmds& commands) { commands.push_entity(Pos{1.0f}); });
using SpawnAndRecord =
    decltype([](Cmds& commands, Spawned& spawned) { spawned.handle = commands.push_entity(Pos{7.0f}); });
using SpawnThenErase = decltype([](Cmds& commands) {
    commands.erase_entity(commands.push_entity(Pos{1.0f}));
});
using CountBefore = decltype([](const Pos&, Counts& counts) { ++counts.before; });
using CountAfter = decltype([](const Pos&, Counts& counts) { ++counts.after; });
using EraseNegative = decltype([](const Pos& pos, Entity entity, Cmds& commands) {
    if (pos.value < 0) {
        commands.erase_entity(entity);
    }
});
using RecordEntities = decltype([](const Pos&, const Entity& entity, Seen& seen) {
    seen.entities.push_back(entity);
});
using EraseTarget = decltype([](const Target& target, Cmds& commands) {
    commands.erase_entity(target.handle);
});
using DuplicateEach = decltype([](const Pos& pos, Cmds& commands) {
    commands.push_entity(Pos{pos.value});
});

// true if a Commands can queue an entity of these component types
template <typename C, typename... Cs>
concept CanQueue = requires(C c, Cs... cs) { c.push_entity(cs...); };
}  // namespace

TEST(Commands, AppliedAtTheEndOfEachStage) {
    Counts counts;
    Manager<Tables, TypePack<Stage<SpawnPos, CountBefore>, Stage<CountAfter>>, TypePack<Counts>>
        manager{counts};

    manager.execute();
    EXPECT_EQ(counts.before, 0) << "Queued, so not there yet in the same stage";
    EXPECT_EQ(counts.after, 1) << "In place for the next stage";

    manager.execute();
    EXPECT_EQ(counts.before, 1) << "Last execute's entity";
    EXPECT_EQ(counts.after, 3) << "Plus this execute's, 1 + 2";
}

TEST(Commands, NoStagesIsOneStage) {
    Counts counts;
    Manager<Tables, TypePack<SpawnPos, CountBefore>, TypePack<Counts>> manager{counts};

    manager.execute();
    EXPECT_EQ(counts.before, 0);

    manager.execute();
    EXPECT_EQ(counts.before, 1) << "Applied once the only stage, all of execute, finished";
}

TEST(Commands, QueuedDuringIterationDoesNotJoinIt) {
    Counts counts;
    Manager<Tables, TypePack<DuplicateEach, CountBefore>, TypePack<Counts>> manager{counts};
    for (int i{}; i < 5; ++i) {
        manager.push_entity(Pos{1.0f});
    }

    manager.execute();
    EXPECT_EQ(counts.before, 5) << "The duplicates wait for the end of the stage";

    counts = {};
    manager.execute();
    EXPECT_EQ(counts.before, 10) << "Each of the 5 was duplicated once, not repeatedly";
}

TEST(Commands, PushReturnsAHandleValidOnceApplied) {
    Spawned spawned;
    Manager<Tables, TypePack<SpawnAndRecord>, TypePack<Spawned>> manager{spawned};

    manager.execute();
    ASSERT_TRUE(manager.is_valid(spawned.handle));
    EXPECT_FLOAT_EQ(manager.get<Pos>(spawned.handle).value, 7.0f);
}

TEST(Commands, EraseAnEntityQueuedThisStage) {
    Counts counts;
    Manager<Tables, TypePack<Stage<SpawnThenErase>, Stage<CountBefore>>, TypePack<Counts>> manager{
        counts};

    manager.execute();
    EXPECT_EQ(counts.before, 0) << "Added and erased at the same stage end";
}

TEST(Commands, EraseTheVisitedEntity) {
    Manager<Tables, TypePack<EraseNegative>, TypePack<>> manager;
    const auto keep = manager.push_entity(Pos{1.0f});
    const auto drop = manager.push_entity(Pos{-1.0f});
    const auto keep_vel = manager.push_entity(Pos{2.0f}, Vel{});
    const auto drop_vel = manager.push_entity(Pos{-2.0f}, Vel{});

    manager.execute();
    EXPECT_TRUE(manager.is_valid(keep));
    EXPECT_FALSE(manager.is_valid(drop));
    EXPECT_TRUE(manager.is_valid(keep_vel)) << "The entity knows its own table";
    EXPECT_FALSE(manager.is_valid(drop_vel));
}

TEST(Commands, EntityMatchesTheHandle) {
    Seen seen;
    Manager<Tables, TypePack<RecordEntities>, TypePack<Seen>> manager{seen};
    const auto pos = manager.push_entity(Pos{});
    const auto pos_vel = manager.push_entity(Pos{}, Vel{});

    manager.execute();
    ASSERT_EQ(seen.entities.size(), 2u);
    EXPECT_EQ(seen.entities[0], (Entity{0, pos.id, pos.validity_id})) << "Tables in listed order";
    EXPECT_EQ(seen.entities[1], (Entity{1, pos_vel.id, pos_vel.validity_id}));
}

TEST(Commands, EraseByHandle) {
    Target target;
    Manager<Tables, TypePack<EraseTarget>, TypePack<Target>> manager{target};
    const auto other = manager.push_entity(Pos{}, Vel{});
    target.handle = manager.push_entity(Pos{}, Vel{});

    manager.execute();
    EXPECT_FALSE(manager.is_valid(target.handle));
    EXPECT_TRUE(manager.is_valid(other));

    manager.execute();  // erasing the now stale handle again does nothing
    EXPECT_TRUE(manager.is_valid(other));
}

TEST(Commands, QueueingNeedsExactlyOneMatchingTable) {
    EXPECT_TRUE((CanQueue<Cmds, Pos>));
    EXPECT_TRUE((CanQueue<Cmds, Vel, Pos>)) << "Any order";
    EXPECT_FALSE((CanQueue<Cmds, Vel>)) << "No table holds only Vel";
    EXPECT_FALSE((CanQueue<Cmds, Pos, Unused>));
}

TEST(Commands, QueryInfoFindsTheEntity) {
    using Info = detail::QueryInfo<EraseNegative>;
    EXPECT_TRUE(Info::takes_entity);
    EXPECT_TRUE((std::is_same_v<Info::Components, TypePack<Pos>>));
    EXPECT_TRUE((std::is_same_v<Info::Resources, TypePack<Cmds>>));
    EXPECT_TRUE(Info::components_first);

    EXPECT_FALSE(detail::QueryInfo<CountBefore>::takes_entity);
    EXPECT_FALSE(detail::QueryInfo<decltype([](Entity, const Pos&) {})>::components_first)
        << "The entity comes after the components";
    EXPECT_FALSE(detail::QueryInfo<decltype([](const Pos&, Counts&, Entity) {})>::components_first)
        << "And before the resources";
}

TEST(Stages, PlainListIsOneStage) {
    EXPECT_TRUE((std::is_same_v<detail::AsStages<SpawnPos, CountBefore>::type,
                                TypePack<Stage<SpawnPos, CountBefore>>>));
    EXPECT_TRUE((std::is_same_v<detail::AsStages<Stage<SpawnPos>, Stage<CountBefore>>::type,
                                TypePack<Stage<SpawnPos>, Stage<CountBefore>>>));
    EXPECT_TRUE((std::is_same_v<detail::AsStages<>::type, TypePack<Stage<>>>));
}

TEST(Stages, FlattenKeepsRunOrder) {
    using Flat = detail::FlattenStages<TypePack<Stage<SpawnPos, CountBefore>, Stage<>, Stage<CountAfter>>>::type;
    EXPECT_TRUE((std::is_same_v<Flat, TypePack<SpawnPos, CountBefore, CountAfter>>));
}

TEST(Stages, ResourceOnlyFirstIsPerStage) {
    EXPECT_TRUE(detail::each_stage_resource_only_first(
        TypePack<Stage<SpawnPos, CountBefore>, Stage<SpawnPos>>{}))
        << "Each stage starts afresh";
    EXPECT_FALSE(detail::each_stage_resource_only_first(TypePack<Stage<CountBefore, SpawnPos>>{}));
    EXPECT_TRUE(detail::each_stage_resource_only_first(TypePack<Stage<>, Stage<>>{}));
}

}  // namespace compecs
