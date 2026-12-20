#include "ecs/utils/lambda_traits.hpp"

#include <string>

#include "gtest/gtest.h"

namespace compecs {

namespace {
using L = decltype([](int a, double b, float& c) { return 5.0f; });
using L2 = decltype([](double a, int b, std::string c) {});
using LInfo = FunctionInfo<L>;
using L2Info = FunctionInfo<L2>;

// noexcept is part of a function's type, so each form needs matching
using NoexceptLambda = decltype([](int, float&) noexcept { return 'c'; });
using NoexceptMutableLambda = decltype([](double) mutable noexcept {});
struct NoexceptStatic {
    static int execute(const int&, long) noexcept { return 0; }
};
}  // namespace

TEST(LambdaTraits, ReturnType) {
    // Should deduce float
    ASSERT_TRUE((std::same_as<float, LInfo::ReturnType>));
    ASSERT_TRUE((std::same_as<void, L2Info::ReturnType>));
}

TEST(LambdaTraits, ArgPacks) {
    ASSERT_TRUE((std::same_as<TypePack<int, double, float&>, LInfo::ArgPack>));
    ASSERT_TRUE((std::same_as<TypePack<int, double, float>, LInfo::DecayedArgPack>));

    ASSERT_TRUE((std::same_as<TypePack<double, int, std::string>, L2Info::ArgPack>));
}

TEST(LambdaTraits, NoexceptCallables) {
    using Info = FunctionInfo<NoexceptLambda>;
    ASSERT_TRUE((std::same_as<char, Info::ReturnType>));
    ASSERT_TRUE((std::same_as<TypePack<int, float&>, Info::ArgPack>));

    ASSERT_TRUE(
        (std::same_as<TypePack<double>, FunctionInfo<NoexceptMutableLambda>::DecayedArgPack>));

    using StaticInfo = Disassemble<decltype(&NoexceptStatic::execute)>;
    ASSERT_TRUE((std::same_as<int, StaticInfo::ReturnType>));
    ASSERT_TRUE((std::same_as<TypePack<int, long>, StaticInfo::DecayedArgPack>));
}

}  // namespace compecs
