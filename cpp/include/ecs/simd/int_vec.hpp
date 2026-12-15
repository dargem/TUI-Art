#pragma once

#include <cassert>
#include <cstdint>

#include "ecs/simd/traits.hpp"

namespace compecs {

using S = simd_traits::Set;

// This is effectively a wrapper around our SIMD Set trait for an int vector register
class alignas(S::bytes) Int32Vec {
   public:
    static constexpr size_t ELEMENTS{S::bytes / sizeof(int32_t)};
    static constexpr size_t BYTES{S::bytes};

    S::__mi data;
    // mem_addr must be aligned to BYTES
    Int32Vec(int32_t* mem_addr)
            : data(S::load_si(reinterpret_cast<S::__mi*>(checkAligned(mem_addr)))) {}

    Int32Vec(S::__mi d) : data(d) {};

    // mem_addr must be aligned to BYTES
    void store(int32_t* mem_addr) const {
        S::store_si(reinterpret_cast<S::__mi*>(checkAligned(mem_addr)), data);
    }

    friend Int32Vec operator+(const Int32Vec& a, const Int32Vec& b) {
        return S::add_epi32(a.data, b.data);
    }

    friend Int32Vec operator-(const Int32Vec& a, const Int32Vec& b) {
        return S::sub_epi32(a.data, b.data);
    }

    // This is a mullo multiply so will trim overflow
    friend Int32Vec operator*(const Int32Vec& a, const Int32Vec& b) {
        return S::mullo_epi32(a.data, b.data);
    }

    Int32Vec operator<<(int bits) { return S::slli_epi32(data, bits); }

    // arithmetic shift so negative values stay negative
    Int32Vec operator>>(int bits) { return S::srai_epi32(data, bits); }

    Int32Vec& operator+=(const Int32Vec& other) {
        data = S::add_epi32(data, other.data);
        return *this;
    }

    Int32Vec& operator-=(const Int32Vec& other) {
        data = S::sub_epi32(data, other.data);
        return *this;
    }

    Int32Vec& operator*=(const Int32Vec& other) {
        data = S::mullo_epi32(data, other.data);
        return *this;
    }

    Int32Vec& operator<<=(int bits) {
        data = S::slli_epi32(data, bits);
        return *this;
    }

    Int32Vec& operator>>=(int bits) {
        data = S::srai_epi32(data, bits);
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