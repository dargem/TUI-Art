#pragma once

#include <cassert>
#include <cstdint>

#include "ecs/simd/traits.hpp"

namespace compecs {

using S = simd_traits::Set;

// This is effectively a wrapper around our SIMD Set trait for a float vector register
class alignas(S::bytes) FloatVec {
   public:
    static constexpr size_t ELEMENTS{S::bytes / sizeof(float)};
    static constexpr size_t BYTES{S::bytes};

    S::__m data;

    // mem_addr must be aligned to BYTES
    FloatVec(const float* mem_addr) : data(S::load_ps(checkAligned(mem_addr))) {}

    // Explicit so an integer register (a plain uint32_t in scalar mode) can't silently convert
    explicit FloatVec(S::__m d) : data(d) {};

    // mem_addr must be aligned to BYTES
    void store(float* mem_addr) const { S::store_ps(checkAligned(mem_addr), data); }

    friend FloatVec operator+(const FloatVec& a, const FloatVec& b) {
        return FloatVec{S::add_ps(a.data, b.data)};
    }

    friend FloatVec operator-(const FloatVec& a, const FloatVec& b) {
        return FloatVec{S::sub_ps(a.data, b.data)};
    }

    friend FloatVec operator*(const FloatVec& a, const FloatVec& b) {
        return FloatVec{S::mul_ps(a.data, b.data)};
    }

    FloatVec& operator+=(const FloatVec& other) {
        data = S::add_ps(data, other.data);
        return *this;
    }

    FloatVec& operator-=(const FloatVec& other) {
        data = S::sub_ps(data, other.data);
        return *this;
    }

    FloatVec& operator*=(const FloatVec& other) {
        data = S::mul_ps(data, other.data);
        return *this;
    }

   private:
    // Asserts before the load/store, an aligned load from a misaligned address crashes on AVX
    template <typename T>
    static T* checkAligned(T* mem_addr) {
        assert(reinterpret_cast<uintptr_t>(mem_addr) % BYTES == 0 && "Misaligned SIMD address");
        return mem_addr;
    }
};

}  // namespace compecs
