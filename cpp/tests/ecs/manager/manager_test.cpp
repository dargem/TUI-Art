#include "ecs/manager/manager.hpp"

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

namespace {
struct Pos : ComponentTag {
    float value{};
};
struct Vel : ComponentTag {
    float value{};
};
struct Unused : ComponentTag {};

// queries are captureless lambdas, so they report back through these
float posSum{};
int posCount{};
int posVelCount{};

using SumPositions = decltype([](const Pos& p) {
    posSum += p.value;
    ++posCount;
});
using CountPosVel = decltype([](const Pos&, const Vel&) { ++posVelCount; });

using PosVelTable = ArchetypeTable<Pos, Vel>;
using PosTable = ArchetypeTable<Pos>;

// true if push_entity accepts these component types
template <typename M, typename... Cs>
concept CanPush = requires(M m, Cs... cs) { m.push_entity(cs...); };

// true if erase_entity accepts this handle type
template <typename M, typename H>
concept CanErase = requires(M m, H h) { m.erase_entity(h); };

// true if get<C> accepts this handle type
template <typename M, typename C, typename H>
concept CanGet = requires(M m, H h) { m.template get<C>(h); };

void resetCounters() {
    posSum = 0;
    posCount = 0;
    posVelCount = 0;
}
}  // namespace

TEST(Manager, PushEntityGoesToMatchingTable) {
    posSum = 0;
    posCount = 0;
    posVelCount = 0;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    auto first = manager.push_entity(Pos{{}, 1}, Vel{{}, 5});
    auto second = manager.push_entity(Vel{{}, 5}, Pos{{}, 2});  // any order
    Pos lvalue{{}, 10};
    EntityHandle third = manager.push_entity(lvalue);  // lvalues work too

    // first two share the Pos+Vel table, the third starts the Pos-only table
    EXPECT_EQ(first.id, 0u);
    EXPECT_EQ(second.id, 1u);
    EXPECT_EQ(third.id, 0u);

    manager.execute();
    EXPECT_EQ(posCount, 3) << "Pos query runs over both tables";
    EXPECT_FLOAT_EQ(posSum, 13.0f);
    EXPECT_EQ(posVelCount, 2) << "Pos+Vel query only runs over the Pos+Vel table";
}

TEST(Manager, PushEntityRequiresExactlyOneMatchingTable) {
    using M = Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>>;
    EXPECT_TRUE((CanPush<M, Pos, Vel>));
    EXPECT_TRUE((CanPush<M, Vel, Pos>));
    EXPECT_TRUE((CanPush<M, Pos>));

    EXPECT_FALSE((CanPush<M, Vel>)) << "No table holds only Vel";
    EXPECT_FALSE((CanPush<M, Pos, Vel, Unused>)) << "No table holds all three";
    EXPECT_FALSE((CanPush<M, Pos, Pos>)) << "Duplicate components can't match a table";

    using Ambiguous =
        Manager<TypePack<ArchetypeTable<Pos, Vel>, ArchetypeTable<Vel, Pos>>, TypePack<>, TypePack<>>;
    EXPECT_FALSE((CanPush<Ambiguous, Pos, Vel>)) << "Two tables match, so it's ambiguous";
}

TEST(Manager, EraseEntityRemovesOnlyThatEntity) {
    resetCounters();
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    auto a = manager.push_entity(Pos{{}, 1}, Vel{});
    auto b = manager.push_entity(Pos{{}, 2}, Vel{});
    auto c = manager.push_entity(Pos{{}, 4});

    EXPECT_TRUE(manager.erase_entity(a));

    manager.execute();
    EXPECT_EQ(posCount, 2);
    EXPECT_FLOAT_EQ(posSum, 6.0f) << "Only a's position should be gone";
    EXPECT_EQ(posVelCount, 1);

    resetCounters();
    EXPECT_TRUE(manager.erase_entity(b));
    EXPECT_TRUE(manager.erase_entity(c));
    manager.execute();
    EXPECT_EQ(posCount, 0) << "Every table should be empty";
    EXPECT_EQ(posVelCount, 0);
}

TEST(Manager, EraseEntityUsesTheHandlesTable) {
    resetCounters();
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    // Both get ID 0, but in different tables
    auto posVel = manager.push_entity(Pos{{}, 1}, Vel{});
    auto pos = manager.push_entity(Pos{{}, 2});
    ASSERT_EQ(posVel.id, pos.id);

    EXPECT_TRUE(manager.erase_entity(pos));

    manager.execute();
    EXPECT_EQ(posCount, 1);
    EXPECT_FLOAT_EQ(posSum, 1.0f) << "The Pos+Vel entity with the same ID must survive";
    EXPECT_EQ(posVelCount, 1);
}

TEST(Manager, EraseEntityRejectsStaleHandles) {
    resetCounters();
    Manager<TypePack<PosTable>, TypePack<SumPositions>, TypePack<>> manager;

    auto a = manager.push_entity(Pos{{}, 1});
    EXPECT_TRUE(manager.erase_entity(a));
    EXPECT_FALSE(manager.erase_entity(a)) << "Second erase of the same handle should do nothing";

    // The freed ID gets reused, but the old handle must not reach the new entity
    auto reused = manager.push_entity(Pos{{}, 8});
    ASSERT_EQ(reused.id, a.id);
    EXPECT_FALSE(manager.erase_entity(a));

    manager.execute();
    EXPECT_EQ(posCount, 1);
    EXPECT_FLOAT_EQ(posSum, 8.0f);

    EXPECT_TRUE(manager.erase_entity(reused));
}

TEST(Manager, EraseEntityRequiresHandleForOneOfItsTables) {
    using M = Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>>;
    EXPECT_TRUE((CanErase<M, EntityHandle<PosVelTable>>));
    EXPECT_TRUE((CanErase<M, EntityHandle<PosTable>>));

    EXPECT_FALSE((CanErase<M, EntityHandle<ArchetypeTable<Vel>>>)) << "Manager has no Vel table";
    EXPECT_FALSE((CanErase<M, EntityHandle<ArchetypeTable<Vel, Pos>>>))
        << "Vel+Pos is a different table type than Pos+Vel";
    EXPECT_FALSE((CanErase<M, PosTable>)) << "Only handles can be erased";

    using Duplicated = Manager<TypePack<PosTable, PosTable>, TypePack<>, TypePack<>>;
    EXPECT_FALSE((CanErase<Duplicated, EntityHandle<PosTable>>)) << "Ambiguous which table";
}

namespace {
// Resources: plain types the manager holds references to and hands to queries
struct Total {
    float sum{};
    int calls{};
};
struct Scale {
    float factor{1};
};

using TotalPositions = decltype([](const Pos& p, Total& total) {
    total.sum += p.value;
    ++total.calls;
});
// Resources asked for in a different order than the manager was given them
using ScaledPosVel = decltype([](Pos& p, const Vel& v, const Scale& scale, Total& total) {
    p.value += v.value * scale.factor;
    ++total.calls;
});
}  // namespace

TEST(Manager, QueryInfoSplitsComponentsFromResources) {
    using Info = detail::QueryInfo<ScaledPosVel>;
    EXPECT_TRUE((std::is_same_v<Info::Components, TypePack<Pos, Vel>>));
    EXPECT_TRUE((std::is_same_v<Info::Resources, TypePack<Scale, Total>>));
    EXPECT_TRUE(Info::componentsFirst);

    EXPECT_TRUE(detail::QueryInfo<SumPositions>::componentsFirst) << "No resources is fine";
    EXPECT_TRUE(detail::QueryInfo<decltype([](Total&) {})>::componentsFirst)
        << "No components is fine";
    EXPECT_FALSE(detail::QueryInfo<decltype([](Total&, const Pos&) {})>::componentsFirst);
    EXPECT_FALSE(detail::QueryInfo<decltype([](const Pos&, Total&, const Vel&) {})>::componentsFirst);
}

TEST(Manager, QueriesReceiveResources) {
    Total total;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<TotalPositions>, TypePack<Total>> manager{
        total};

    manager.push_entity(Pos{{}, 1}, Vel{});
    manager.push_entity(Pos{{}, 2});
    manager.execute();

    EXPECT_EQ(total.calls, 2) << "Runs once per Pos entity across both tables";
    EXPECT_FLOAT_EQ(total.sum, 3.0f) << "Writes go to the caller's resource, not a copy";
}

TEST(Manager, QueriesReceiveResourcesInTheirOwnOrder) {
    Total total;
    Scale scale{.factor = 10};
    Manager<TypePack<PosVelTable, PosTable>, TypePack<ScaledPosVel, TotalPositions>,
            TypePack<Total, Scale>>
        manager{total, scale};

    manager.push_entity(Pos{{}, 1}, Vel{{}, 2});
    manager.push_entity(Pos{{}, 5});
    manager.execute();

    // ScaledPosVel moves the Pos+Vel entity to 1 + 2 * 10 = 21 before TotalPositions reads it
    EXPECT_EQ(total.calls, 3);
    EXPECT_FLOAT_EQ(total.sum, 26.0f);
}

namespace {
struct Ticks {
    int count{};
    int callsSeen{-1};  // Total::calls when the tick ran
};

using Tick = decltype([](Ticks& ticks, const Total& total) {
    ++ticks.count;
    ticks.callsSeen = total.calls;
});

int noArgRuns{};
using NoArgs = decltype([] { ++noArgRuns; });
}  // namespace

TEST(Manager, ResourceOnlyQueriesRunOncePerExecute) {
    EXPECT_TRUE(detail::QueryInfo<Tick>::resourceOnly);
    EXPECT_TRUE(detail::QueryInfo<NoArgs>::resourceOnly);
    EXPECT_FALSE(detail::QueryInfo<TotalPositions>::resourceOnly);

    Total total;
    Ticks ticks;
    noArgRuns = 0;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<Tick, NoArgs, TotalPositions>,
            TypePack<Total, Ticks>>
        manager{total, ticks};

    manager.execute();
    EXPECT_EQ(ticks.count, 1) << "Runs even with no entities";
    EXPECT_EQ(noArgRuns, 1);

    // Enough entities that each table is walked in more than one chunk
    for (int i{}; i < 40; ++i) {
        manager.push_entity(Pos{{}, 1}, Vel{});
        manager.push_entity(Pos{{}, 1});
    }
    manager.execute();
    EXPECT_EQ(ticks.count, 2) << "Once per execute, not per table, chunk or entity";
    EXPECT_EQ(noArgRuns, 2);
    EXPECT_EQ(ticks.callsSeen, 0) << "Runs before the queries that take components";
    EXPECT_EQ(total.calls, 80);
}

TEST(Manager, ResourceOnlyQueriesMustComeFirst) {
    EXPECT_TRUE(detail::resourceOnlyQueriesFirst<>());
    EXPECT_TRUE((detail::resourceOnlyQueriesFirst<Tick, NoArgs, TotalPositions, SumPositions>()));
    EXPECT_TRUE((detail::resourceOnlyQueriesFirst<Tick, NoArgs>())) << "All resource only";
    EXPECT_TRUE((detail::resourceOnlyQueriesFirst<TotalPositions, SumPositions>()))
        << "None resource only";

    EXPECT_FALSE((detail::resourceOnlyQueriesFirst<TotalPositions, Tick>()));
    EXPECT_FALSE((detail::resourceOnlyQueriesFirst<Tick, TotalPositions, NoArgs>()));
}

TEST(Manager, GetReadsAndWritesTheHandlesEntity) {
    Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>> manager;

    // Both get ID 0, but in different tables
    auto posVel = manager.push_entity(Pos{{}, 1}, Vel{{}, 2});
    auto pos = manager.push_entity(Pos{{}, 3});
    ASSERT_EQ(posVel.id, pos.id);

    EXPECT_FLOAT_EQ(manager.get<Pos>(posVel).value, 1.0f);
    EXPECT_FLOAT_EQ(manager.get<Vel>(posVel).value, 2.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(pos).value, 3.0f) << "Same ID, different table";

    manager.get<Pos>(pos).value = 30;
    EXPECT_FLOAT_EQ(manager.get<Pos>(pos).value, 30.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(posVel).value, 1.0f) << "Write only reaches its own entity";

    const auto& constManager = manager;
    EXPECT_FLOAT_EQ(constManager.get<Pos>(pos).value, 30.0f);
}

TEST(Manager, GetSeesChangesMadeByQueries) {
    Total total;
    Scale scale{.factor = 10};
    Manager<TypePack<PosVelTable>, TypePack<ScaledPosVel>, TypePack<Scale, Total>> manager{scale,
                                                                                           total};

    auto a = manager.push_entity(Pos{{}, 1}, Vel{{}, 2});
    auto b = manager.push_entity(Pos{{}, 5}, Vel{{}, 1});
    ASSERT_TRUE(manager.erase_entity(a));  // b moves into a's old row
    manager.execute();

    EXPECT_FLOAT_EQ(manager.get<Pos>(b).value, 15.0f);
}

TEST(Manager, IsValidTracksErasure) {
    Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>> manager;
    auto a = manager.push_entity(Pos{});
    EXPECT_TRUE(manager.is_valid(a));

    ASSERT_TRUE(manager.erase_entity(a));
    EXPECT_FALSE(manager.is_valid(a));

    auto reused = manager.push_entity(Pos{});
    ASSERT_EQ(reused.id, a.id);
    EXPECT_FALSE(manager.is_valid(a)) << "A reused ID doesn't revive the old handle";
    EXPECT_TRUE(manager.is_valid(reused));
    EXPECT_DEBUG_DEATH((void)manager.get<Pos>(a), "stale handle")
        << "Reading through a stale handle would give the reused entity's data";
}

TEST(Manager, GetRequiresTheComponentAndOneOfItsTables) {
    using M = Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>>;
    EXPECT_TRUE((CanGet<M, Pos, EntityHandle<PosVelTable>>));
    EXPECT_TRUE((CanGet<M, Vel, EntityHandle<PosVelTable>>));
    EXPECT_TRUE((CanGet<M, Pos, EntityHandle<PosTable>>));

    EXPECT_FALSE((CanGet<M, Vel, EntityHandle<PosTable>>)) << "Pos only entities have no Vel";
    EXPECT_FALSE((CanGet<M, Unused, EntityHandle<PosVelTable>>));
    EXPECT_FALSE((CanGet<M, Pos, EntityHandle<ArchetypeTable<Pos, Unused>>>))
        << "Manager has no Pos+Unused table";

    using Duplicated = Manager<TypePack<PosTable, PosTable>, TypePack<>, TypePack<>>;
    EXPECT_FALSE((CanGet<Duplicated, Pos, EntityHandle<PosTable>>)) << "Ambiguous which table";
}

}  // namespace compecs
