#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/lanes/lanes.hpp"
#include "ecs/manager/manager.hpp"
#include "ecs/query/query.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

namespace {
struct X : BasicComponent<X, float> {
    using BasicComponent::BasicComponent;
};
struct DX : BasicComponent<DX, float> {
    using BasicComponent::BasicComponent;
};
struct Id : BasicComponent<Id, int32_t> {
    using BasicComponent::BasicComponent;
};
// Not a lane component, a table holding it can still run lane queries on its other columns
struct Label {
    using component_tag = void;
    int value{};
};

struct Step {
    float size{};
};
struct Seen {
    std::size_t elements{};
    int wide_calls{};
    int scalar_calls{};
};
struct Sum {
    float total{};
};
struct SumBeforeMoving {
    float total{};
};

// Full width lanes per call
constexpr std::size_t WIDTH = Lanes<X>::ELEMENTS;

struct Integrate {
    template <typename S>
    static void operator()(Lanes<X, S>& x, const Lanes<DX, S>& dx, const Step& step) {
        x += dx * FloatVec<S>::splat(step.size);
    }
};

// A non static operator(). Takes DX by value, so its change must not reach the table
struct CountElements {
    template <typename S>
    void operator()(const Lanes<X, S>&, Lanes<DX, S> dx, Seen& seen) {
        dx += FloatVec<S>::splat(100.0f);
        seen.elements += Lanes<X, S>::ELEMENTS;
        if constexpr (std::is_same_v<S, simd_traits::Scalar>) {
            ++seen.scalar_calls;
        } else {
            ++seen.wide_calls;
        }
    }
};

struct BumpIds {
    template <typename S>
    static void operator()(Lanes<Id, S>& id) {
        id += Int32Vec<S>::splat(1);
    }
};

using SumX = decltype([](const X& x, Sum& sum) { sum.total += x; });

using BumpIdsLambda =
    decltype([]<typename S>(Lanes<Id, S>& id) { id += Int32Vec<S>::splat(1); });

using MovingTable = ArchetypeTable<X, DX, Label>;
using StillTable = ArchetypeTable<X>;
}  // namespace

TEST(LaneQuery, RecognisedByTemplatedCallOperator) {
    EXPECT_TRUE(LaneQuery<Integrate>);
    EXPECT_TRUE(LaneQuery<CountElements>);
    EXPECT_TRUE(LaneQuery<BumpIdsLambda>);
    EXPECT_FALSE(LaneQuery<SumX>);
    EXPECT_FALSE(LaneQuery<decltype([](auto&) {})>) << "operator()<Scalar> exists, but not Lanes";

    using Info = detail::QueryInfo<Integrate>;
    EXPECT_TRUE(Info::is_lane);
    EXPECT_FALSE(Info::resource_only);
    EXPECT_TRUE(Info::components_first);
    EXPECT_TRUE((std::is_same_v<Info::Components, TypePack<X, DX>>));
    EXPECT_TRUE((std::is_same_v<Info::Resources, TypePack<Step>>));
    EXPECT_FALSE(detail::QueryInfo<SumX>::is_lane);
}

TEST(LaneQuery, WritesBackOnlyNonConstReferences) {
    EXPECT_TRUE(detail::WritesBack<Lanes<X>&>);
    EXPECT_FALSE(detail::WritesBack<const Lanes<X>&>);
    EXPECT_FALSE(detail::WritesBack<Lanes<X>>);
}

TEST(LaneQuery, RunsFullWidthThenTheRemainder) {
    Step step{.size = 0.5f};
    Manager<TypePack<MovingTable, StillTable>, TypePack<Integrate>, TypePack<Step>> manager{step};

    // Several full width calls plus a remainder
    const std::size_t count = 3 * WIDTH + 3;
    std::vector<EntityHandle<MovingTable>> moving;
    for (std::size_t i{}; i < count; ++i) {
        moving.push_back(manager.push_entity(X{static_cast<float>(i)}, DX{2.0f}, Label{}));
    }
    auto still = manager.push_entity(X{7.0f});

    manager.execute();

    for (std::size_t i{}; i < count; ++i) {
        EXPECT_FLOAT_EQ(manager.get<X>(moving[i]), static_cast<float>(i) + 1.0f) << "entity " << i;
        EXPECT_FLOAT_EQ(manager.get<DX>(moving[i]), 2.0f) << "const lanes aren't stored back";
    }
    EXPECT_FLOAT_EQ(manager.get<X>(still), 7.0f) << "A table without DX doesn't match";
}

TEST(LaneQuery, CoversEveryEntityExactlyOnce) {
    Seen seen;
    Manager<TypePack<MovingTable>, TypePack<CountElements>, TypePack<Seen>> manager{seen};

    const std::size_t count = 2 * WIDTH + 1;
    std::vector<EntityHandle<MovingTable>> handles;
    for (std::size_t i{}; i < count; ++i) {
        handles.push_back(manager.push_entity(X{}, DX{1.0f}, Label{}));
    }
    manager.execute();

    EXPECT_EQ(seen.elements, count);
    if constexpr (WIDTH > 1) {
        EXPECT_EQ(seen.wide_calls, 2);
        EXPECT_EQ(seen.scalar_calls, 1);
    } else {
        // No SIMD compiled in, so the full width lanes are the scalar ones
        EXPECT_EQ(seen.scalar_calls, static_cast<int>(count));
    }

    for (const auto& handle : handles) {
        EXPECT_FLOAT_EQ(manager.get<DX>(handle), 1.0f) << "Lanes taken by value aren't stored back";
    }
}

TEST(LaneQuery, IntegerLanes) {
    Manager<TypePack<ArchetypeTable<Id>>, TypePack<BumpIds>, TypePack<>> manager;
    const std::size_t count = WIDTH + 2;
    std::vector<EntityHandle<ArchetypeTable<Id>>> handles;
    for (std::size_t i{}; i < count; ++i) {
        handles.push_back(manager.push_entity(Id{static_cast<int32_t>(i) * 10}));
    }
    manager.execute();
    manager.execute();

    for (std::size_t i{}; i < count; ++i) {
        EXPECT_EQ(static_cast<int32_t>(manager.get<Id>(handles[i])),
                  static_cast<int32_t>(i) * 10 + 2);
    }
}

TEST(LaneQuery, RunsATemplatedLambda) {
    Manager<TypePack<ArchetypeTable<Id>>, TypePack<BumpIds, BumpIdsLambda>, TypePack<>> manager;
    const std::size_t count = WIDTH + 2;
    std::vector<EntityHandle<ArchetypeTable<Id>>> handles;
    for (std::size_t i{}; i < count; ++i) {
        handles.push_back(manager.push_entity(Id{static_cast<int32_t>(i)}));
    }
    manager.execute();

    for (std::size_t i{}; i < count; ++i) {
        EXPECT_EQ(static_cast<int32_t>(manager.get<Id>(handles[i])), static_cast<int32_t>(i) + 2)
            << "Bumped once by the struct, once by the lambda";
    }
}

TEST(LaneQuery, RunsInOrderWithLambdaQueries) {
    Step step{.size = 1.0f};
    SumBeforeMoving before;
    Sum after;
    using SumBefore = decltype([](const X& x, SumBeforeMoving& sum) { sum.total += x; });
    Manager<TypePack<MovingTable, StillTable>, TypePack<SumBefore, Integrate, SumX>,
            TypePack<Step, SumBeforeMoving, Sum>>
        manager{step, before, after};

    const std::size_t count = WIDTH + 1;
    for (std::size_t i{}; i < count; ++i) {
        (void)manager.push_entity(X{1.0f}, DX{2.0f}, Label{});
    }
    (void)manager.push_entity(X{5.0f});

    manager.execute();

    // Each query finishes over every table before the next starts, so SumBefore sees every moving
    // X still at 1 and SumX sees every one moved to 1 + 2 = 3. Both see the still entity's 5
    const float moving = static_cast<float>(count);
    EXPECT_FLOAT_EQ(before.total, moving * 1.0f + 5.0f);
    EXPECT_FLOAT_EQ(after.total, moving * 3.0f + 5.0f);
}

namespace {
struct Frozen {
    using component_tag = void;
};

// Moves only entities with a Label, taking X and DX as lanes
struct IntegrateLabelled {
    using Required = TypePack<Label>;

    template <typename S>
    static void operator()(Lanes<X, S>& x, const Lanes<DX, S>& dx) {
        x += dx;
    }
};

// Moves every entity with X and DX that isn't Frozen
struct IntegrateUnfrozen {
    using Excluded = TypePack<Frozen>;

    template <typename S>
    void operator()(Lanes<X, S>& x, const Lanes<DX, S>& dx) const {
        x += dx;
    }
};

using UnlabelledTable = ArchetypeTable<X, DX>;
using FrozenTable = ArchetypeTable<X, DX, Label, Frozen>;
}  // namespace

TEST(LaneQuery, QueryInfoAddsRequiredAndExcluded) {
    using Required = detail::QueryInfo<IntegrateLabelled>;
    EXPECT_TRUE(Required::is_lane);
    EXPECT_TRUE((std::is_same_v<Required::Components, TypePack<X, DX>>));
    EXPECT_TRUE((std::is_same_v<Required::RequiredComponents, TypePack<X, DX, Label>>));
    EXPECT_TRUE((std::is_same_v<Required::ExcludedComponents, TypePack<>>));

    using Excluded = detail::QueryInfo<IntegrateUnfrozen>;
    EXPECT_TRUE((std::is_same_v<Excluded::RequiredComponents, TypePack<X, DX>>));
    EXPECT_TRUE((std::is_same_v<Excluded::ExcludedComponents, TypePack<Frozen>>));

    using Plain = detail::QueryInfo<Integrate>;
    EXPECT_TRUE((std::is_same_v<Plain::RequiredComponents, TypePack<X, DX>>));
    EXPECT_TRUE((std::is_same_v<Plain::ExcludedComponents, TypePack<>>));
}

TEST(LaneQuery, RequiredAndExcludedPickTables) {
    Manager<TypePack<MovingTable, UnlabelledTable, FrozenTable>,
            TypePack<IntegrateLabelled, IntegrateUnfrozen>, TypePack<>>
        manager;

    // Enough for full width calls and a remainder in each table
    const std::size_t count = WIDTH + 1;
    std::vector<EntityHandle<MovingTable>> labelled;
    std::vector<EntityHandle<UnlabelledTable>> unlabelled;
    std::vector<EntityHandle<FrozenTable>> frozen;
    for (std::size_t i{}; i < count; ++i) {
        labelled.push_back(manager.push_entity(X{}, DX{1.0f}, Label{}));
        unlabelled.push_back(manager.push_entity(X{}, DX{1.0f}));
        frozen.push_back(manager.push_entity(X{}, DX{1.0f}, Label{}, Frozen{}));
    }
    manager.execute();

    for (std::size_t i{}; i < count; ++i) {
        EXPECT_FLOAT_EQ(manager.get<X>(labelled[i]), 2.0f) << "Labelled and unfrozen, both run";
        EXPECT_FLOAT_EQ(manager.get<X>(unlabelled[i]), 1.0f) << "Only IntegrateUnfrozen runs";
        EXPECT_FLOAT_EQ(manager.get<X>(frozen[i]), 1.0f) << "Only IntegrateLabelled runs";
    }
}

TEST(LaneQuery, FollowsEntitiesAfterErase) {
    Step step{.size = 1.0f};
    Manager<TypePack<MovingTable>, TypePack<Integrate>, TypePack<Step>> manager{step};

    const std::size_t count = 2 * WIDTH + 1;
    std::vector<EntityHandle<MovingTable>> handles;
    for (std::size_t i{}; i < count; ++i) {
        handles.push_back(manager.push_entity(X{static_cast<float>(i)}, DX{1.0f}, Label{}));
    }
    // The last entity moves into row 0
    ASSERT_TRUE(manager.erase_entity(handles[0]));
    manager.execute();

    for (std::size_t i{1}; i < count; ++i) {
        EXPECT_FLOAT_EQ(manager.get<X>(handles[i]), static_cast<float>(i) + 1.0f);
    }
}

}  // namespace compecs
