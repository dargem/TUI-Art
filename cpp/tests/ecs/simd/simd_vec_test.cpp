#include <cstdint>

#include "ecs/simd/float_vec.hpp"
#include "ecs/simd/int_vec.hpp"
#include "ecs/simd/uint_vec.hpp"
#include "gtest/gtest.h"

// These run against whichever instruction set SIMD_MODE compiled in (scalar, AVX, AVX2 or AVX512)

namespace compecs {

TEST(SimdVec, FloatArithmetic) {
    alignas(FloatVec<>::BYTES) float a[FloatVec<>::ELEMENTS];
    alignas(FloatVec<>::BYTES) float b[FloatVec<>::ELEMENTS];
    alignas(FloatVec<>::BYTES) float out[FloatVec<>::ELEMENTS];
    for (size_t i{}; i < FloatVec<>::ELEMENTS; ++i) {
        a[i] = 1.5f + static_cast<float>(i);
        b[i] = 2.25f;
    }

    (FloatVec<>(a) + FloatVec<>(b)).store(out);
    for (size_t i{}; i < FloatVec<>::ELEMENTS; ++i) EXPECT_FLOAT_EQ(out[i], a[i] + 2.25f);

    (FloatVec<>(a) - FloatVec<>(b)).store(out);
    for (size_t i{}; i < FloatVec<>::ELEMENTS; ++i) EXPECT_FLOAT_EQ(out[i], a[i] - 2.25f);

    (FloatVec<>(a) * FloatVec<>(b)).store(out);
    for (size_t i{}; i < FloatVec<>::ELEMENTS; ++i) EXPECT_FLOAT_EQ(out[i], a[i] * 2.25f);

    FloatVec<> acc(a);
    acc += FloatVec<>(b);
    acc *= FloatVec<>(b);
    acc -= FloatVec<>(b);
    acc.store(out);
    for (size_t i{}; i < FloatVec<>::ELEMENTS; ++i) {
        EXPECT_FLOAT_EQ(out[i], (a[i] + 2.25f) * 2.25f - 2.25f);
    }
}

TEST(SimdVec, IntShiftRightKeepsSign) {
    alignas(Int32Vec<>::BYTES) int32_t a[Int32Vec<>::ELEMENTS];
    for (size_t i{}; i < Int32Vec<>::ELEMENTS; ++i) a[i] = -8 * static_cast<int32_t>(i + 1);

    Int32Vec<> v(a);
    (v >> 1).store(a);
    for (size_t i{}; i < Int32Vec<>::ELEMENTS; ++i) EXPECT_EQ(a[i], -4 * static_cast<int32_t>(i + 1));

    v >>= 2;
    v.store(a);
    for (size_t i{}; i < Int32Vec<>::ELEMENTS; ++i) EXPECT_EQ(a[i], -2 * static_cast<int32_t>(i + 1));
}

TEST(SimdVec, UIntShiftRightIsLogical) {
    alignas(UInt32Vec<>::BYTES) uint32_t a[UInt32Vec<>::ELEMENTS];
    for (size_t i{}; i < UInt32Vec<>::ELEMENTS; ++i) a[i] = 0x80000000u;

    (UInt32Vec<>(a) >> 1).store(a);
    for (size_t i{}; i < UInt32Vec<>::ELEMENTS; ++i) EXPECT_EQ(a[i], 0x40000000u);
}

}  // namespace compecs
