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

}  // namespace compecs
