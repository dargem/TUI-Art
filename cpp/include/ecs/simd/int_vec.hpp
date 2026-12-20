#pragma once

#include <cassert>
#include <cstdint>

#include "ecs/simd/traits.hpp"

namespace compecs {

// This is effectively a wrapper around a SIMD instruction set's int vector register. S is an
// InstructionSetTraits, by default the widest one compiled in. simd_traits::Scalar gives a single
// element version, for the elements left over after the full width registers
template <typename S = simd_traits::Set>
class alignas(S::bytes) Int32Vec {
   public:
    using Traits = S;
    static constexpr size_t ELEMENTS{S::bytes / sizeof(int32_t)};
    static constexpr size_t BYTES{S::bytes};

    typename S::__mi data;
    // mem_addr must be aligned to BYTES
    Int32Vec(const int32_t* mem_addr)
            : data(S::load_si(reinterpret_cast<const typename S::__mi*>(check_aligned(mem_addr)))) {}

    Int32Vec(typename S::__mi d) : data(d) {};

    // Every element set to val
    static Int32Vec splat(int32_t val) { return S::set1_epi32(val); }

    // mem_addr must be aligned to BYTES
    void store(int32_t* mem_addr) const {
        S::store_si(reinterpret_cast<typename S::__mi*>(check_aligned(mem_addr)), data);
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

    Int32Vec operator<<(int bits) const { return S::slli_epi32(data, bits); }

    // arithmetic shift so negative values stay negative
    Int32Vec operator>>(int bits) const { return S::srai_epi32(data, bits); }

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
    static T* check_aligned(T* mem_addr) {
        assert(reinterpret_cast<uintptr_t>(mem_addr) % BYTES == 0 && "Misaligned SIMD address");
        return mem_addr;
    }
};

}  // namespace compecs
