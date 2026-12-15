#include "ecs/utils/packs.hpp"

#include <string>
#include <type_traits>

#include "gtest/gtest.h"

namespace compecs {

template <typename T>
struct IntConvertible : std::bool_constant<std::convertible_to<T, int>> {};

TEST(PackTests, PackFilter) {
    using A = TypePack<double, int, std::string, long>;
    using R = PackFilter<IntConvertible, A>::Result;

    ASSERT_TRUE((std::same_as<TypePack<double, int, long>, R>));
}

TEST(PackTests, PackFilterOnEmptyPack) {
    using R = PackFilter<IntConvertible, TypePack<>>::Result;
    ASSERT_TRUE((std::same_as<TypePack<>, R>));
}

TEST(PackTests, PackFilterRemovingEverything) {
    using R = PackFilter<IntConvertible, TypePack<std::string>>::Result;
    ASSERT_TRUE((std::same_as<TypePack<>, R>));
}

TEST(PackTests, IsTypePackAcceptsPacks) {
    // the hard check can only be tested on packs, anything else is a compile error
    EXPECT_TRUE(IsTypePack<TypePack<>>);
    EXPECT_TRUE((IsTypePack<TypePack<int, double>>));
}

TEST(PackTests, IsTypePackSoftIsTrueOrFalse) {
    EXPECT_TRUE(IsTypePackSoft<TypePack<>>);
    EXPECT_TRUE((IsTypePackSoft<TypePack<int, double>>));

    EXPECT_FALSE(IsTypePackSoft<int>);
    EXPECT_FALSE((IsTypePackSoft<std::tuple<int, double>>));
    EXPECT_FALSE(IsTypePackSoft<TypePack<int>&>) << "References are not packs";
}

}  // namespace compecs