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
}  // namespace

TEST(Manager, PushEntityGoesToMatchingTable) {
    posSum = 0;
    posCount = 0;
    posVelCount = 0;
    Manager<TypePack<PosVelTable, PosTable>, TypePack<SumPositions, CountPosVel>>
        manager;

    EntityHandle first = manager.push_entity(Pos{{}, 1}, Vel{{}, 5});
    EntityHandle second = manager.push_entity(Vel{{}, 5}, Pos{{}, 2});  // any order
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
    using M = Manager<TypePack<PosVelTable, PosTable>, TypePack<>>;
    EXPECT_TRUE((CanPush<M, Pos, Vel>));
    EXPECT_TRUE((CanPush<M, Vel, Pos>));
    EXPECT_TRUE((CanPush<M, Pos>));

    EXPECT_FALSE((CanPush<M, Vel>)) << "No table holds only Vel";
    EXPECT_FALSE((CanPush<M, Pos, Vel, Unused>)) << "No table holds all three";
    EXPECT_FALSE((CanPush<M, Pos, Pos>)) << "Duplicate components can't match a table";

    using Ambiguous = Manager<TypePack<ArchetypeTable<Pos, Vel>, ArchetypeTable<Vel, Pos>>, TypePack<>>;
    EXPECT_FALSE((CanPush<Ambiguous, Pos, Vel>)) << "Two tables match, so it's ambiguous";
}

}  // namespace compecs
