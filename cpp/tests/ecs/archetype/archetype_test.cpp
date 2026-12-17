#include "ecs/archetype/archetype.hpp"

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <vector>

#include "ecs/components/component.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

struct IntComponent : public ComponentTag {
    int value{};
};

struct FloatComponent : public ComponentTag {
    float value{};
};

TEST(ArchetypeTable, ColumnsFromTypePackMatchesPlainColumns) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    (void)table.pushBack(IntComponent{{}, 1}, FloatComponent{{}, 1.5f});
    (void)table.pushBack(IntComponent{{}, 2}, FloatComponent{{}, 2.5f});

    auto plain = table.columns<IntComponent, FloatComponent>();
    auto packed = table.columns<TypePack<IntComponent, FloatComponent>>();

    EXPECT_TRUE((std::same_as<decltype(plain), decltype(packed)>));
    ASSERT_EQ(std::ranges::size(packed), 2u);

    int row{};
    for (auto [i, f] : packed) {
        EXPECT_EQ(i.value, row + 1);
        EXPECT_EQ(f.value, row + 1.5f);
        ++row;
    }
}

TEST(ArchetypeTable, ColumnsFromTypePackIsWritable) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    (void)table.pushBack(IntComponent{{}, 1}, FloatComponent{{}, 0.0f});

    for (auto [f] : table.columns<TypePack<FloatComponent>>()) {
        f.value = 3.0f;
    }

    EXPECT_EQ(table.column<FloatComponent>()[0].value, 3.0f);
}

// sorted copy of the int column so tests don't depend on swap and pop ordering
std::vector<int> sortedInts(ArchetypeTable<IntComponent, FloatComponent>& table) {
    std::vector<int> out;
    for (const auto& c : table.column<IntComponent>()) {
        out.push_back(c.value);
    }
    std::ranges::sort(out);
    return out;
}

TEST(ArchetypeTable, EraseRemovesOnlyThatEntity) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.pushBack(IntComponent{{}, 1}, FloatComponent{});
    auto b = table.pushBack(IntComponent{{}, 2}, FloatComponent{});
    auto c = table.pushBack(IntComponent{{}, 3}, FloatComponent{});

    EXPECT_TRUE(table.erase(b));
    EXPECT_EQ(table.size(), 2u);
    EXPECT_EQ(sortedInts(table), (std::vector<int>{1, 3}));
    EXPECT_TRUE(table.isValid(a));
    EXPECT_FALSE(table.isValid(b));
    EXPECT_TRUE(table.isValid(c));

    // c was swapped into b's old slot, its handle must still find it
    EXPECT_TRUE(table.erase(c));
    EXPECT_EQ(sortedInts(table), (std::vector<int>{1}));
    EXPECT_TRUE(table.erase(a));
    EXPECT_EQ(table.size(), 0u);
}

TEST(ArchetypeTable, DoubleEraseIsRejected) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.pushBack(IntComponent{{}, 1}, FloatComponent{});
    (void)table.pushBack(IntComponent{{}, 2}, FloatComponent{});

    EXPECT_TRUE(table.erase(a));
    EXPECT_FALSE(table.erase(a)) << "Second erase of the same handle should do nothing";
    EXPECT_EQ(sortedInts(table), (std::vector<int>{2}));
}

TEST(ArchetypeTable, StaleHandleCannotEraseReusedID) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.pushBack(IntComponent{{}, 1}, FloatComponent{});
    (void)table.pushBack(IntComponent{{}, 2}, FloatComponent{});

    EXPECT_TRUE(table.erase(a));
    auto reused = table.pushBack(IntComponent{{}, 3}, FloatComponent{});
    ASSERT_EQ(reused.id, a.id) << "Test expects the freed ID to be reused";

    EXPECT_FALSE(table.isValid(a));
    EXPECT_FALSE(table.erase(a)) << "Stale handle must not erase the new entity";
    EXPECT_EQ(sortedInts(table), (std::vector<int>{2, 3}));
    EXPECT_TRUE(table.erase(reused));
    EXPECT_EQ(sortedInts(table), (std::vector<int>{2}));
}

TEST(ArchetypeTable, HandleFromAnotherTableSizeIsInvalid) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    EXPECT_FALSE(table.isValid(EntityHandle<decltype(table)>{5, 0}));
    EXPECT_FALSE(table.erase(EntityHandle<decltype(table)>{5, 0}));
}

TEST(ArchetypeTable, SingleComponentColumnsStillWorks) {
    // columns<A>() must still pick the plain overload, not hit the TypePack one
    ArchetypeTable<IntComponent> table;
    (void)table.pushBack(IntComponent{{}, 7});

    for (auto [i] : table.columns<IntComponent>()) {
        EXPECT_EQ(i.value, 7);
    }
}

TEST(ArchetypeTable, GetFollowsEntityThroughSwapPop) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.pushBack(IntComponent{{}, 1}, FloatComponent{{}, 1.5f});
    auto b = table.pushBack(IntComponent{{}, 2}, FloatComponent{{}, 2.5f});
    auto c = table.pushBack(IntComponent{{}, 3}, FloatComponent{{}, 3.5f});

    EXPECT_EQ(table.get<IntComponent>(b).value, 2);
    EXPECT_FLOAT_EQ(table.get<FloatComponent>(b).value, 2.5f);

    // c is the last row, so erasing a moves c into a's old row
    ASSERT_TRUE(table.erase(a));
    EXPECT_EQ(table.get<IntComponent>(c).value, 3);
    EXPECT_FLOAT_EQ(table.get<FloatComponent>(c).value, 3.5f);
    EXPECT_EQ(table.get<IntComponent>(b).value, 2);

    table.get<IntComponent>(c).value = 30;
    const auto& constTable = table;
    EXPECT_EQ(constTable.get<IntComponent>(c).value, 30);
}

TEST(ArchetypeTable, ColumnsStayAlignedAsTheyGrow) {
    using Table = ArchetypeTable<IntComponent, FloatComponent>;
    EXPECT_EQ(COLUMN_ALIGNMENT<IntComponent> % simd_traits::Set::bytes, 0u)
        << "A full width SIMD load from the start of a column must be aligned";

    Table table;
    // Enough pushes for the columns to reallocate several times
    for (int i{}; i < 1000; ++i) {
        (void)table.pushBack(IntComponent{{}, i}, FloatComponent{});
        ASSERT_EQ(reinterpret_cast<uintptr_t>(table.column<IntComponent>().data()) %
                      COLUMN_ALIGNMENT<IntComponent>,
                  0u);
        ASSERT_EQ(reinterpret_cast<uintptr_t>(table.column<FloatComponent>().data()) %
                      COLUMN_ALIGNMENT<FloatComponent>,
                  0u);
    }
}

}  // namespace compecs
