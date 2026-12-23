#include <string>

#include "ecs/utils/compositions.hpp"
#include "ecs/utils/lambda_traits.hpp"
#include "ecs/utils/packs.hpp"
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

struct A {
    using component_tag = void;
};
struct B {
    using component_tag = void;
};
struct C {
    using component_tag = void;
};

struct D {
    using component_tag = void;
};

struct F1 {
    using Required = TypePack<A>;
    using Excluded = TypePack<C>;

    void operator()(const B&) {}
};

// Only one of the two lists declared, the other should default to empty
struct OnlyRequired {
    using Required = TypePack<A, C>;

    void operator()(B&) {}
};

struct OnlyExcluded {
    using Excluded = TypePack<A, D>;

    void operator()(const B&, C&) {}
};

// Neither declared, behaves like a lambda
struct Plain {
    void operator()(A&, const B&) {}
};

// Explicitly empty lists
struct EmptyLists {
    using Required = TypePack<>;
    using Excluded = TypePack<>;

    void operator()(A&) {}
};

// Every operator() qualifier routes through a different Disassemble specialization,
// all of which must keep Class so Required/Excluded are still found
struct ConstOp {
    using Required = TypePack<A>;
    using Excluded = TypePack<C>;

    void operator()(const B&) const {}
};

struct NoexceptOp {
    using Required = TypePack<A>;
    using Excluded = TypePack<C>;

    void operator()(const B&) noexcept {}
};

struct ConstNoexceptOp {
    using Required = TypePack<A>;
    using Excluded = TypePack<C>;

    void operator()(const B&) const noexcept {}
};

// Templated operator(), as used by SIMD queries
struct TemplatedOp {
    using Required = TypePack<A>;
    using Excluded = TypePack<C, D>;

    template <typename S>
    void operator()(S, const B&) {}
};

// Tag only query: no arguments, matching purely on Required
struct TagOnly {
    using Required = TypePack<A, B>;
    using Excluded = TypePack<C>;

    void operator()() {}
};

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

TEST(StructTraits, ExclusionsInclusions) {
    using Info = FunctionInfo<F1>;

    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B>, Info::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<C>, Info::ExcludedPack>));
    ASSERT_FALSE((IsIntersecting<Info::RequiredPack, Info::ExcludedPack>));
}

TEST(StructTraits, OnlyRequired) {
    using Info = FunctionInfo<OnlyRequired>;

    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B, C>, Info::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, Info::ExcludedPack>));
}

TEST(StructTraits, OnlyExcluded) {
    using Info = FunctionInfo<OnlyExcluded>;

    // Required falls back to just the decayed arguments
    ASSERT_TRUE((std::same_as<Info::DecayedArgPack, Info::RequiredPack>));
    ASSERT_TRUE((IsPermutationPacks<TypePack<B, C>, Info::RequiredPack>));
    ASSERT_TRUE((IsPermutationPacks<TypePack<A, D>, Info::ExcludedPack>));
}

TEST(StructTraits, NeitherDeclared) {
    using Info = FunctionInfo<Plain>;

    ASSERT_TRUE((std::same_as<TypePack<A, B>, Info::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, Info::ExcludedPack>));
}

TEST(StructTraits, ExplicitlyEmpty) {
    using Info = FunctionInfo<EmptyLists>;

    ASSERT_TRUE((std::same_as<TypePack<A>, Info::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, Info::ExcludedPack>));
}

TEST(StructTraits, RequiredUsesDecayedArgs) {
    // const B& in the signature must show up as plain B
    using Info = FunctionInfo<F1>;

    ASSERT_TRUE((OneOfPack<B, Info::RequiredPack>));
    ASSERT_FALSE((OneOfPack<const B&, Info::RequiredPack>));
}

TEST(StructTraits, QualifiedOperators) {
    using Const = FunctionInfo<ConstOp>;
    using Noexcept = FunctionInfo<NoexceptOp>;
    using ConstNoexcept = FunctionInfo<ConstNoexceptOp>;

    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B>, Const::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<C>, Const::ExcludedPack>));

    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B>, Noexcept::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<C>, Noexcept::ExcludedPack>));

    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B>, ConstNoexcept::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<C>, ConstNoexcept::ExcludedPack>));
}

TEST(StructTraits, TemplatedOperator) {
    using Info = Disassemble<decltype(&TemplatedOp::template operator()<int>)>;

    ASSERT_TRUE((IsPermutationPacks<TypePack<int, B, A>, Info::RequiredPack>));
    ASSERT_TRUE((IsPermutationPacks<TypePack<C, D>, Info::ExcludedPack>));
}

TEST(StructTraits, TagOnly) {
    using Info = FunctionInfo<TagOnly>;

    ASSERT_TRUE((std::same_as<TypePack<>, Info::DecayedArgPack>));
    ASSERT_TRUE((IsPermutationPacks<TypePack<A, B>, Info::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<C>, Info::ExcludedPack>));
}

TEST(StructTraits, LambdasHaveNoExtras) {
    // A closure can't declare member types, so Required is just its arguments
    ASSERT_TRUE((std::same_as<LInfo::DecayedArgPack, LInfo::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, LInfo::ExcludedPack>));

    using MutableInfo = FunctionInfo<NoexceptMutableLambda>;
    ASSERT_TRUE((std::same_as<TypePack<double>, MutableInfo::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, MutableInfo::ExcludedPack>));
}

TEST(StructTraits, FreeFunctionsHaveNoExtras) {
    // Free and static functions are routed through Disassemble<void> as the class
    using StaticInfo = Disassemble<decltype(&NoexceptStatic::execute)>;
    ASSERT_TRUE((std::same_as<TypePack<int, long>, StaticInfo::RequiredPack>));
    ASSERT_TRUE((std::same_as<TypePack<>, StaticInfo::ExcludedPack>));
}

}  // namespace compecs
