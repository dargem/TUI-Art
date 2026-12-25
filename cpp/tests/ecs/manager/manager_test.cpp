#include "ecs/manager/manager.hpp"

#include <type_traits>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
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

// queries are captureless lambdas, so they report back through these
float pos_sum{};
int pos_count{};
int pos_vel_count{};

using SumPositions = decltype([](const Pos& p) {
    pos_sum += p.value;
    ++pos_count;
});
using CountPosVel = decltype([](const Pos&, const Vel&) { ++pos_vel_count; });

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

void reset_counters() {
    pos_sum = 0;
    pos_count = 0;
    pos_vel_count = 0;
}
}  // namespace

TEST(Manager, PushEntityGoesToMatchingTable) {
    pos_sum = 0;
    pos_count = 0;
    pos_vel_count = 0;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    auto first = manager.push_entity(Pos{1}, Vel{5});
    auto second = manager.push_entity(Vel{5}, Pos{2});  // any order
    Pos lvalue{10};
    EntityHandle third = manager.push_entity(lvalue);  // lvalues work too

    // first two share the Pos+Vel table, the third starts the Pos-only table
    EXPECT_EQ(first.id, 0u);
    EXPECT_EQ(second.id, 1u);
    EXPECT_EQ(third.id, 0u);

    manager.execute();
    EXPECT_EQ(pos_count, 3) << "Pos query runs over both tables";
    EXPECT_FLOAT_EQ(pos_sum, 13.0f);
    EXPECT_EQ(pos_vel_count, 2) << "Pos+Vel query only runs over the Pos+Vel table";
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
    reset_counters();
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    auto a = manager.push_entity(Pos{1}, Vel{});
    auto b = manager.push_entity(Pos{2}, Vel{});
    auto c = manager.push_entity(Pos{4});

    EXPECT_TRUE(manager.erase_entity(a));

    manager.execute();
    EXPECT_EQ(pos_count, 2);
    EXPECT_FLOAT_EQ(pos_sum, 6.0f) << "Only a's position should be gone";
    EXPECT_EQ(pos_vel_count, 1);

    reset_counters();
    EXPECT_TRUE(manager.erase_entity(b));
    EXPECT_TRUE(manager.erase_entity(c));
    manager.execute();
    EXPECT_EQ(pos_count, 0) << "Every table should be empty";
    EXPECT_EQ(pos_vel_count, 0);
}

TEST(Manager, EraseEntityUsesTheHandlesTable) {
    reset_counters();
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>, TypePack<>> manager;

    // Both get ID 0, but in different tables
    auto pos_vel = manager.push_entity(Pos{1}, Vel{});
    auto pos = manager.push_entity(Pos{2});
    ASSERT_EQ(pos_vel.id, pos.id);

    EXPECT_TRUE(manager.erase_entity(pos));

    manager.execute();
    EXPECT_EQ(pos_count, 1);
    EXPECT_FLOAT_EQ(pos_sum, 1.0f) << "The Pos+Vel entity with the same ID must survive";
    EXPECT_EQ(pos_vel_count, 1);
}

TEST(Manager, EraseEntityRejectsStaleHandles) {
    reset_counters();
    Manager<TypePack<PosTable>, TypePack<SumPositions>, TypePack<>> manager;

    auto a = manager.push_entity(Pos{1});
    EXPECT_TRUE(manager.erase_entity(a));
    EXPECT_FALSE(manager.erase_entity(a)) << "Second erase of the same handle should do nothing";

    // The freed ID gets reused, but the old handle must not reach the new entity
    auto reused = manager.push_entity(Pos{8});
    ASSERT_EQ(reused.id, a.id);
    EXPECT_FALSE(manager.erase_entity(a));

    manager.execute();
    EXPECT_EQ(pos_count, 1);
    EXPECT_FLOAT_EQ(pos_sum, 8.0f);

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
    EXPECT_TRUE(Info::components_first);

    EXPECT_TRUE(detail::QueryInfo<SumPositions>::components_first) << "No resources is fine";
    EXPECT_TRUE(detail::QueryInfo<decltype([](Total&) {})>::components_first)
        << "No components is fine";
    EXPECT_FALSE(detail::QueryInfo<decltype([](Total&, const Pos&) {})>::components_first);
    EXPECT_FALSE(detail::QueryInfo<decltype([](const Pos&, Total&, const Vel&) {})>::components_first);
}

TEST(Manager, QueriesReceiveResources) {
    Total total;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<TotalPositions>, TypePack<Total>> manager{
        total};

    manager.push_entity(Pos{1}, Vel{});
    manager.push_entity(Pos{2});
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

    manager.push_entity(Pos{1}, Vel{2});
    manager.push_entity(Pos{5});
    manager.execute();

    // ScaledPosVel moves the Pos+Vel entity to 1 + 2 * 10 = 21 before TotalPositions reads it
    EXPECT_EQ(total.calls, 3);
    EXPECT_FLOAT_EQ(total.sum, 26.0f);
}

namespace {
struct Ticks {
    int count{};
    int calls_seen{-1};  // Total::calls when the tick ran
};

using Tick = decltype([](Ticks& ticks, const Total& total) {
    ++ticks.count;
    ticks.calls_seen = total.calls;
});

int no_arg_runs{};
using NoArgs = decltype([] { ++no_arg_runs; });
}  // namespace

TEST(Manager, ResourceOnlyQueriesRunOncePerExecute) {
    EXPECT_TRUE(detail::QueryInfo<Tick>::resource_only);
    EXPECT_TRUE(detail::QueryInfo<NoArgs>::resource_only);
    EXPECT_FALSE(detail::QueryInfo<TotalPositions>::resource_only);

    Total total;
    Ticks ticks;
    no_arg_runs = 0;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<Tick, NoArgs, TotalPositions>,
            TypePack<Total, Ticks>>
        manager{total, ticks};

    manager.execute();
    EXPECT_EQ(ticks.count, 1) << "Runs even with no entities";
    EXPECT_EQ(no_arg_runs, 1);

    // Enough entities that each table is walked in more than one chunk
    for (int i{}; i < 40; ++i) {
        manager.push_entity(Pos{1}, Vel{});
        manager.push_entity(Pos{1});
    }
    manager.execute();
    EXPECT_EQ(ticks.count, 2) << "Once per execute, not per table, chunk or entity";
    EXPECT_EQ(no_arg_runs, 2);
    EXPECT_EQ(ticks.calls_seen, 0) << "Runs before the queries that take components";
    EXPECT_EQ(total.calls, 80);
}

TEST(Manager, ResourceOnlyQueriesMustComeFirst) {
    EXPECT_TRUE(detail::resource_only_queries_first<>());
    EXPECT_TRUE((detail::resource_only_queries_first<Tick, NoArgs, TotalPositions, SumPositions>()));
    EXPECT_TRUE((detail::resource_only_queries_first<Tick, NoArgs>())) << "All resource only";
    EXPECT_TRUE((detail::resource_only_queries_first<TotalPositions, SumPositions>()))
        << "None resource only";

    EXPECT_FALSE((detail::resource_only_queries_first<TotalPositions, Tick>()));
    EXPECT_FALSE((detail::resource_only_queries_first<Tick, TotalPositions, NoArgs>()));
}

TEST(Manager, GetReadsAndWritesTheHandlesEntity) {
    Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>> manager;

    // Both get ID 0, but in different tables
    auto pos_vel = manager.push_entity(Pos{1}, Vel{2});
    auto pos = manager.push_entity(Pos{3});
    ASSERT_EQ(pos_vel.id, pos.id);

    EXPECT_FLOAT_EQ(manager.get<Pos>(pos_vel).value, 1.0f);
    EXPECT_FLOAT_EQ(manager.get<Vel>(pos_vel).value, 2.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(pos).value, 3.0f) << "Same ID, different table";

    manager.get<Pos>(pos).value = 30;
    EXPECT_FLOAT_EQ(manager.get<Pos>(pos).value, 30.0f);
    EXPECT_FLOAT_EQ(manager.get<Pos>(pos_vel).value, 1.0f) << "Write only reaches its own entity";

    const auto& const_manager = manager;
    EXPECT_FLOAT_EQ(const_manager.get<Pos>(pos).value, 30.0f);
}

TEST(Manager, GetSeesChangesMadeByQueries) {
    Total total;
    Scale scale{.factor = 10};
    Manager<TypePack<PosVelTable>, TypePack<ScaledPosVel>, TypePack<Scale, Total>> manager{scale,
                                                                                           total};

    auto a = manager.push_entity(Pos{1}, Vel{2});
    auto b = manager.push_entity(Pos{5}, Vel{1});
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

TEST(Manager, DefaultHandleIsNeverValid) {
    Manager<TypePack<PosVelTable, PosTable>, TypePack<>, TypePack<>> manager;
    (void)manager.push_entity(Pos{});
    (void)manager.push_entity(Pos{}, Vel{});
    EXPECT_FALSE(manager.is_valid(EntityHandle<PosTable>{}));
    EXPECT_FALSE(manager.is_valid(EntityHandle<PosVelTable>{}));
    EXPECT_FALSE(manager.erase_entity(EntityHandle<PosTable>{}));
}

namespace {
int noexcept_runs{};
using NoexceptQuery = decltype([](const Pos&, Total& total) noexcept {
    ++noexcept_runs;
    ++total.calls;
});
}  // namespace

TEST(Manager, NoexceptQueriesRun) {
    noexcept_runs = 0;
    Total total{};
    Manager<TypePack<PosTable>, TypePack<NoexceptQuery>, TypePack<Total>> manager(total);
    (void)manager.push_entity(Pos{});
    (void)manager.push_entity(Pos{});
    manager.execute();
    EXPECT_EQ(noexcept_runs, 2);
    EXPECT_EQ(total.calls, 2);
}

namespace {
struct Frozen {
    using component_tag = void;
};

int required_runs{};
int excluded_runs{};
int both_runs{};

// Runs over tables with Pos and Vel, only taking Pos
struct PosWhereVel {
    using Required = TypePack<Vel>;
    void operator()(const Pos&) { ++required_runs; }
};

// Runs over tables with Pos but no Frozen
struct PosUnlessFrozen {
    using Excluded = TypePack<Frozen>;
    void operator()(const Pos&) const { ++excluded_runs; }
};

struct MovingUnfrozen {
    using Required = TypePack<Vel>;
    using Excluded = TypePack<Frozen>;
    void operator()(const Pos&, Total& total) noexcept {
        ++both_runs;
        ++total.calls;
    }
};

using FrozenPosVelTable = ArchetypeTable<Pos, Vel, Frozen>;
using FrozenPosTable = ArchetypeTable<Pos, Frozen>;
}  // namespace

TEST(Manager, QueryInfoAddsRequiredAndExcluded) {
    using Info = detail::QueryInfo<MovingUnfrozen>;
    EXPECT_TRUE((std::is_same_v<Info::Components, TypePack<Pos>>)) << "Still only what it takes";
    EXPECT_TRUE((std::is_same_v<Info::RequiredComponents, TypePack<Pos, Vel>>));
    EXPECT_TRUE((std::is_same_v<Info::ExcludedComponents, TypePack<Frozen>>));
    EXPECT_TRUE((std::is_same_v<Info::Resources, TypePack<Total>>)) << "Resources aren't required";

    using Plain = detail::QueryInfo<SumPositions>;
    EXPECT_TRUE((std::is_same_v<Plain::RequiredComponents, TypePack<Pos>>));
    EXPECT_TRUE((std::is_same_v<Plain::ExcludedComponents, TypePack<>>));
}

TEST(Manager, RequiredAndExcludedPickTables) {
    required_runs = 0;
    excluded_runs = 0;
    both_runs = 0;
    Total total;
    Manager<TypePack<PosVelTable, PosTable, FrozenPosVelTable, FrozenPosTable>,
            TypePack<PosWhereVel, PosUnlessFrozen, MovingUnfrozen>, TypePack<Total>>
        manager{total};

    (void)manager.push_entity(Pos{}, Vel{});
    (void)manager.push_entity(Pos{}, Vel{});
    (void)manager.push_entity(Pos{});
    (void)manager.push_entity(Pos{}, Vel{}, Frozen{});
    (void)manager.push_entity(Pos{}, Frozen{});
    manager.execute();

    EXPECT_EQ(required_runs, 3) << "Every entity with Vel, frozen or not";
    EXPECT_EQ(excluded_runs, 3) << "Every entity without Frozen, with Vel or not";
    EXPECT_EQ(both_runs, 2) << "Only the PosVelTable entities";
    EXPECT_EQ(total.calls, 2);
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
