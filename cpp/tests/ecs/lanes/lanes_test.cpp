#include "ecs/lanes/lanes.hpp"

#include <cstdint>
#include <string>
#include <type_traits>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/simd/traits.hpp"
#include "gtest/gtest.h"

// The typed tests run for the widest instruction set SIMD_MODE compiled in and for the scalar
// set, the two widths a query will be run with

namespace compecs {

namespace {
struct Pos : BasicComponent<Pos, float> {
    using BasicComponent::BasicComponent;
};
struct Vel : BasicComponent<Vel, float> {
    using BasicComponent::BasicComponent;
};
struct Offset : BasicComponent<Offset, int32_t> {
    using BasicComponent::BasicComponent;
};
struct Flags : BasicComponent<Flags, uint32_t> {
    using BasicComponent::BasicComponent;
};

// Not lane components
struct Vec2 {
    using component_tag = void;
    float x{};
    float y{};
};
struct Wide : BasicComponent<Wide, double> {};
struct ExtraField : BasicComponent<ExtraField, float> {
    float more{};
};
}  // namespace

TEST(Lanes, LaneComponentIsASingle32BitValue) {
    EXPECT_TRUE(LaneComponent<Pos>);
    EXPECT_TRUE(LaneComponent<Offset>);
    EXPECT_TRUE(LaneComponent<Flags>);

    EXPECT_FALSE(LaneComponent<Vec2>) << "No ValueType, and two values per component";
    EXPECT_FALSE(LaneComponent<Wide>) << "No double vector type";
    EXPECT_FALSE(LaneComponent<ExtraField>) << "Not laid out as just its value";
    EXPECT_FALSE(LaneComponent<float>) << "Not a component";
}

TEST(Lanes, ScalarLanesHoldOneElement) {
    EXPECT_EQ((Lanes<Pos, simd_traits::Scalar>::ELEMENTS), 1u);
    EXPECT_EQ((Lanes<Offset, simd_traits::Scalar>::ELEMENTS), 1u);
    EXPECT_EQ((Lanes<Pos>::ELEMENTS), simd_traits::Set::bytes / sizeof(float));
}

TEST(Lanes, ExposesItsComponentAndInstructionSet) {
    using L = Lanes<Vel, simd_traits::Scalar>;
    EXPECT_TRUE((std::is_same_v<L::ComponentType, Vel>));
    EXPECT_TRUE((std::is_same_v<L::Traits, simd_traits::Scalar>));
    EXPECT_TRUE((std::is_same_v<L::Vec, FloatVec<simd_traits::Scalar>>));
    EXPECT_TRUE((std::is_same_v<Lanes<Offset>::Vec, Int32Vec<>>));
    EXPECT_TRUE((std::is_same_v<Lanes<Flags>::Vec, UInt32Vec<>>));

    EXPECT_TRUE(IsLanes<L>);
    EXPECT_FALSE(IsLanes<FloatVec<>>);
    EXPECT_FALSE(IsLanes<Vel>);
}

template <typename S>
class LanesWidth : public ::testing::Test {};

using Widths = ::testing::Types<simd_traits::Set, simd_traits::Scalar>;

// Named by position, Set and Scalar are the same type when no AVX set is compiled in
struct WidthNames {
    template <typename S>
    static std::string GetName(int index) {
        return index == 0 ? "Set" : "Scalar";
    }
};
TYPED_TEST_SUITE(LanesWidth, Widths, WidthNames);

TYPED_TEST(LanesWidth, MixesComponentsAndStoresBack) {
    using S = TypeParam;
    using PosLanes = Lanes<Pos, S>;
    constexpr size_t N = PosLanes::ELEMENTS;

    alignas(PosLanes::BYTES) Pos pos[N];
    alignas(PosLanes::BYTES) Vel vel[N];
    for (size_t i{}; i < N; ++i) {
        pos[i] = Pos{static_cast<float>(i)};
        vel[i] = Vel{2.0f + static_cast<float>(i)};
    }

    PosLanes p{pos};
    const Lanes<Vel, S> v{vel};
    p += v * FloatVec<S>::splat(0.5f);
    p.store(pos);

    for (size_t i{}; i < N; ++i) {
        EXPECT_FLOAT_EQ(pos[i], static_cast<float>(i) + (2.0f + static_cast<float>(i)) * 0.5f);
        EXPECT_FLOAT_EQ(vel[i], 2.0f + static_cast<float>(i)) << "Only stored lanes change";
    }
}

TYPED_TEST(LanesWidth, MathResultsAssignBackToLanes) {
    using S = TypeParam;
    using PosLanes = Lanes<Pos, S>;
    constexpr size_t N = PosLanes::ELEMENTS;

    alignas(PosLanes::BYTES) Pos pos[N];
    for (size_t i{}; i < N; ++i) {
        pos[i] = Pos{static_cast<float>(i) + 1.0f};
    }

    PosLanes p{pos};
    p = p * p - FloatVec<S>::splat(1.0f);
    p.store(pos);

    for (size_t i{}; i < N; ++i) {
        const float x = static_cast<float>(i) + 1.0f;
        EXPECT_FLOAT_EQ(pos[i], x * x - 1.0f);
    }
}

TYPED_TEST(LanesWidth, IntegerLanesKeepTheirShiftKind) {
    using S = TypeParam;
    constexpr size_t N = Lanes<Offset, S>::ELEMENTS;

    alignas(Lanes<Offset, S>::BYTES) Offset offsets[N];
    alignas(Lanes<Flags, S>::BYTES) Flags flags[N];
    for (size_t i{}; i < N; ++i) {
        offsets[i] = Offset{-8 * static_cast<int32_t>(i + 1)};
        flags[i] = Flags{0x80000000u};
    }

    const Lanes<Offset, S> o{offsets};
    const Lanes<Flags, S> f{flags};
    Lanes<Offset, S>{o >> 1}.store(offsets);
    Lanes<Flags, S>{f >> 1}.store(flags);

    for (size_t i{}; i < N; ++i) {
        EXPECT_EQ(offsets[i], -4 * static_cast<int32_t>(i + 1)) << "Arithmetic, keeps the sign";
        EXPECT_EQ(flags[i], 0x40000000u) << "Logical, shifts in zeros";
    }
}

TYPED_TEST(LanesWidth, LoadsStraightFromATableColumn) {
    using S = TypeParam;
    using PosLanes = Lanes<Pos, S>;
    constexpr size_t N = PosLanes::ELEMENTS;

    ArchetypeTable<Pos, Vel> table;
    // Several full width chunks plus a remainder
    const size_t count = 3 * N + 1;
    for (size_t i{}; i < count; ++i) {
        (void)table.push_back(Pos{static_cast<float>(i)}, Vel{1.0f});
    }

    auto& pos = table.template column<Pos>();
    auto& vel = table.template column<Vel>();
    size_t i{};
    for (; i + N <= count; i += N) {
        PosLanes p{pos.data() + i};
        p += Lanes<Vel, S>{vel.data() + i};
        p.store(pos.data() + i);
    }

    for (size_t j{}; j < i; ++j) {
        EXPECT_FLOAT_EQ(pos[j], static_cast<float>(j) + 1.0f);
    }
    for (size_t j{i}; j < count; ++j) {
        EXPECT_FLOAT_EQ(pos[j], static_cast<float>(j)) << "The remainder isn't touched";
    }
}

}  // namespace compecs
