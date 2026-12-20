#include "ecs/components/component.hpp"

#include <concepts>
#include <type_traits>

#include "gtest/gtest.h"

namespace compecs {

namespace {
struct Tagged {
    using component_tag = void;
    float value{};
};
struct Compared {
    using component_tag = void;
    float value{};
    bool operator==(const Compared&) const = default;
};
struct Untagged {
    float value{};
};
struct Basic : BasicComponent<Basic, float> {
    using BasicComponent::BasicComponent;
};
}  // namespace

TEST(Component, TaggedTypesAreComponents) {
    EXPECT_TRUE(Component<Tagged>);
    EXPECT_TRUE(Component<const Tagged&>) << "References and const are looked through";
    EXPECT_TRUE(Component<Basic>) << "BasicComponent gives its users the tag";
    EXPECT_FALSE(Component<Untagged>) << "Without the tag it's a resource";
    EXPECT_FALSE(Component<float>);
}

TEST(Component, StayPlainAggregates) {
    EXPECT_TRUE(std::is_aggregate_v<Tagged>);
    constexpr Tagged tagged{7.0f};  // no {} for a base
    EXPECT_FLOAT_EQ(tagged.value, 7.0f);
    EXPECT_EQ(sizeof(Tagged), sizeof(float));
}

TEST(Component, ComparedOnlyWhenAsked) {
    EXPECT_FALSE(std::equality_comparable<Tagged>) << "No comparison that ignores the members";
    EXPECT_TRUE(std::equality_comparable<Compared>);
    EXPECT_NE(Compared{1.0f}, Compared{2.0f});
}

}  // namespace compecs
