#include "ecs/archetype/archetype.hpp"

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <utility>
#include <vector>

#include "ecs/components/component.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/packs.hpp"
#include "gtest/gtest.h"

namespace compecs {

struct IntComponent {
    using component_tag = void;
    int value{};
};

struct FloatComponent {
    using component_tag = void;
    float value{};
};

TEST(ArchetypeTable, ColumnsFromTypePackMatchesPlainColumns) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    (void)table.push_back(IntComponent{1}, FloatComponent{1.5f});
    (void)table.push_back(IntComponent{2}, FloatComponent{2.5f});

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
    (void)table.push_back(IntComponent{1}, FloatComponent{0.0f});

    for (auto [f] : table.columns<TypePack<FloatComponent>>()) {
        f.value = 3.0f;
    }

    EXPECT_EQ(table.column<FloatComponent>()[0].value, 3.0f);
}

// sorted copy of the int column so tests don't depend on swap and pop ordering
std::vector<int> sorted_ints(ArchetypeTable<IntComponent, FloatComponent>& table) {
    std::vector<int> out;
    for (const auto& c : table.column<IntComponent>()) {
        out.push_back(c.value);
    }
    std::ranges::sort(out);
    return out;
}

TEST(ArchetypeTable, EraseRemovesOnlyThatEntity) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{});
    auto b = table.push_back(IntComponent{2}, FloatComponent{});
    auto c = table.push_back(IntComponent{3}, FloatComponent{});

    EXPECT_TRUE(table.erase(b));
    EXPECT_EQ(table.size(), 2u);
    EXPECT_EQ(sorted_ints(table), (std::vector<int>{1, 3}));
    EXPECT_TRUE(table.is_valid(a));
    EXPECT_FALSE(table.is_valid(b));
    EXPECT_TRUE(table.is_valid(c));

    // c was swapped into b's old slot, its handle must still find it
    EXPECT_TRUE(table.erase(c));
    EXPECT_EQ(sorted_ints(table), (std::vector<int>{1}));
    EXPECT_TRUE(table.erase(a));
    EXPECT_EQ(table.size(), 0u);
}

TEST(ArchetypeTable, DoubleEraseIsRejected) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{});
    (void)table.push_back(IntComponent{2}, FloatComponent{});

    EXPECT_TRUE(table.erase(a));
    EXPECT_FALSE(table.erase(a)) << "Second erase of the same handle should do nothing";
    EXPECT_EQ(sorted_ints(table), (std::vector<int>{2}));
}

TEST(ArchetypeTable, StaleHandleCannotEraseReusedID) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{});
    (void)table.push_back(IntComponent{2}, FloatComponent{});

    EXPECT_TRUE(table.erase(a));
    auto reused = table.push_back(IntComponent{3}, FloatComponent{});
    ASSERT_EQ(reused.id, a.id) << "Test expects the freed ID to be reused";

    EXPECT_FALSE(table.is_valid(a));
    EXPECT_FALSE(table.erase(a)) << "Stale handle must not erase the new entity";
    EXPECT_EQ(sorted_ints(table), (std::vector<int>{2, 3}));
    EXPECT_TRUE(table.erase(reused));
    EXPECT_EQ(sorted_ints(table), (std::vector<int>{2}));
}

TEST(ArchetypeTable, HandleFromAnotherTableSizeIsInvalid) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    EXPECT_FALSE(table.is_valid(EntityHandle<decltype(table)>{5, 0}));
    EXPECT_FALSE(table.erase(EntityHandle<decltype(table)>{5, 0}));
}

TEST(ArchetypeTable, SingleComponentColumnsStillWorks) {
    // columns<A>() must still pick the plain overload, not hit the TypePack one
    ArchetypeTable<IntComponent> table;
    (void)table.push_back(IntComponent{7});

    for (auto [i] : table.columns<IntComponent>()) {
        EXPECT_EQ(i.value, 7);
    }
}

TEST(ArchetypeTable, GetFollowsEntityThroughSwapPop) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{1.5f});
    auto b = table.push_back(IntComponent{2}, FloatComponent{2.5f});
    auto c = table.push_back(IntComponent{3}, FloatComponent{3.5f});

    EXPECT_EQ(table.get<IntComponent>(b).value, 2);
    EXPECT_FLOAT_EQ(table.get<FloatComponent>(b).value, 2.5f);

    // c is the last row, so erasing a moves c into a's old row
    ASSERT_TRUE(table.erase(a));
    EXPECT_EQ(table.get<IntComponent>(c).value, 3);
    EXPECT_FLOAT_EQ(table.get<FloatComponent>(c).value, 3.5f);
    EXPECT_EQ(table.get<IntComponent>(b).value, 2);

    table.get<IntComponent>(c).value = 30;
    const auto& const_table = table;
    EXPECT_EQ(const_table.get<IntComponent>(c).value, 30);
}

TEST(ArchetypeTable, ColumnsStayAlignedAsTheyGrow) {
    using Table = ArchetypeTable<IntComponent, FloatComponent>;
    EXPECT_EQ(COLUMN_ALIGNMENT<IntComponent> % simd_traits::Set::bytes, 0u)
        << "A full width SIMD load from the start of a column must be aligned";

    Table table;
    // Enough pushes for the columns to reallocate several times
    for (int i{}; i < 1000; ++i) {
        (void)table.push_back(IntComponent{i}, FloatComponent{});
        ASSERT_EQ(reinterpret_cast<uintptr_t>(table.column<IntComponent>().data()) %
                      COLUMN_ALIGNMENT<IntComponent>,
                  0u);
        ASSERT_EQ(reinterpret_cast<uintptr_t>(table.column<FloatComponent>().data()) %
                      COLUMN_ALIGNMENT<FloatComponent>,
                  0u);
    }
}

TEST(ArchetypeTable, DefaultHandleIsNeverValid) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    const EntityHandle<ArchetypeTable<IntComponent, FloatComponent>> null{};
    EXPECT_FALSE(table.is_valid(null));

    auto first = table.push_back(IntComponent{1}, FloatComponent{});
    ASSERT_EQ(first.id, null.id) << "The first entity takes ID 0, the same as a null handle";
    EXPECT_FALSE(table.is_valid(null)) << "but its validity ID differs";
    EXPECT_FALSE(table.erase(null));
    EXPECT_EQ(table.size(), 1u);

    (void)table.queue_push(IntComponent{2}, FloatComponent{});
    table.apply_queued();
    EXPECT_FALSE(table.is_valid(null)) << "Queued pushes start valid IDs at the same place";
}

TEST(ArchetypeTable, QueuedPushIsInvalidUntilApplied) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    (void)table.push_back(IntComponent{1}, FloatComponent{});

    auto queued = table.queue_push(FloatComponent{2.5f}, IntComponent{2});  // any order
    EXPECT_FALSE(table.is_valid(queued)) << "Not added until applied";
    EXPECT_EQ(table.size(), 1u);
    EXPECT_TRUE(table.has_queued());

    table.apply_queued();
    EXPECT_FALSE(table.has_queued());
    ASSERT_TRUE(table.is_valid(queued));
    EXPECT_EQ(table.size(), 2u);
    EXPECT_EQ(table.get<IntComponent>(queued).value, 2);
    EXPECT_FLOAT_EQ(table.get<FloatComponent>(queued).value, 2.5f);
}

TEST(ArchetypeTable, QueuedPushesReuseFreedIDs) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{});
    (void)table.push_back(IntComponent{2}, FloatComponent{});
    ASSERT_TRUE(table.erase(a));

    auto reused = table.queue_push(IntComponent{3}, FloatComponent{});
    auto fresh = table.queue_push(IntComponent{4}, FloatComponent{});
    EXPECT_EQ(reused.id, a.id) << "The freed ID is taken first";
    EXPECT_NE(fresh.id, a.id);

    table.apply_queued();
    EXPECT_FALSE(table.is_valid(a)) << "The old handle stays stale";
    ASSERT_TRUE(table.is_valid(reused));
    ASSERT_TRUE(table.is_valid(fresh));
    EXPECT_EQ(table.get<IntComponent>(reused).value, 3);
    EXPECT_EQ(table.get<IntComponent>(fresh).value, 4);
}

TEST(ArchetypeTable, QueuedEraseCanTakeAQueuedPush) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto keep = table.queue_push(IntComponent{1}, FloatComponent{});
    auto drop = table.queue_push(IntComponent{2}, FloatComponent{});
    table.queue_erase(drop);

    table.apply_queued();
    EXPECT_EQ(table.size(), 1u) << "Added then erased in the same batch";
    EXPECT_FALSE(table.is_valid(drop));
    ASSERT_TRUE(table.is_valid(keep));
    EXPECT_EQ(table.get<IntComponent>(keep).value, 1);
}

TEST(ArchetypeTable, QueuedErasesAndPushesMix) {
    ArchetypeTable<IntComponent, FloatComponent> table;
    auto a = table.push_back(IntComponent{1}, FloatComponent{});
    auto b = table.push_back(IntComponent{2}, FloatComponent{});
    auto c = table.push_back(IntComponent{3}, FloatComponent{});

    table.queue_erase(a);
    table.queue_erase(a);  // twice, the second is stale by then and ignored
    auto d = table.queue_push(IntComponent{4}, FloatComponent{});
    table.queue_erase(c);
    table.apply_queued();

    EXPECT_EQ(table.size(), 2u);
    EXPECT_FALSE(table.is_valid(a));
    EXPECT_FALSE(table.is_valid(c));
    ASSERT_TRUE(table.is_valid(b));
    ASSERT_TRUE(table.is_valid(d));
    EXPECT_EQ(table.get<IntComponent>(b).value, 2);
    EXPECT_EQ(table.get<IntComponent>(d).value, 4);

    // The freed IDs go to the next queued pushes without disturbing the live ones
    auto e = table.queue_push(IntComponent{5}, FloatComponent{});
    auto f = table.queue_push(IntComponent{6}, FloatComponent{});
    table.apply_queued();
    EXPECT_EQ(table.size(), 4u);
    for (auto [handle, value] : {std::pair{b, 2}, {d, 4}, {e, 5}, {f, 6}}) {
        ASSERT_TRUE(table.is_valid(handle));
        EXPECT_EQ(table.get<IntComponent>(handle).value, value);
    }
}

}  // namespace compecs
