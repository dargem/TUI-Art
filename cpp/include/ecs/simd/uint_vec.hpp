#pragma once

#include <cassert>
#include <cstdint>

#include "ecs/simd/traits.hpp"

namespace compecs {

// This is effectively a wrapper around a SIMD instruction set's unsigned int vector register. S is an
// InstructionSetTraits, by default the widest one compiled in. simd_traits::Scalar gives a single
// element version, for the elements left over after the full width registers
template <typename S = simd_traits::Set>
class alignas(S::bytes) UInt32Vec {
   public:
    using Traits = S;
    static constexpr size_t ELEMENTS{S::bytes / sizeof(uint32_t)};
    static constexpr size_t BYTES{S::bytes};

    typename S::__mi data;
    // mem_addr must be aligned to BYTES
    UInt32Vec(const uint32_t* mem_addr)
            : data(S::load_si(reinterpret_cast<const typename S::__mi*>(check_aligned(mem_addr)))) {}

    UInt32Vec(typename S::__mi d) : data(d) {};

    // Every element set to val
    static UInt32Vec splat(uint32_t val) { return S::set1_epi32(static_cast<int>(val)); }

    // mem_addr must be aligned to BYTES
    void store(uint32_t* mem_addr) const {
        S::store_si(reinterpret_cast<typename S::__mi*>(check_aligned(mem_addr)), data);
    }

    friend UInt32Vec operator+(const UInt32Vec& a, const UInt32Vec& b) {
        return S::add_epi32(a.data, b.data);
    }

    friend UInt32Vec operator-(const UInt32Vec& a, const UInt32Vec& b) {
        return S::sub_epi32(a.data, b.data);
    }

    // This is a mullo multiply so will trim overflow
    friend UInt32Vec operator*(const UInt32Vec& a, const UInt32Vec& b) {
        return S::mullo_epi32(a.data, b.data);
    }

    UInt32Vec operator<<(int bits) const { return S::slli_epi32(data, bits); }

    UInt32Vec operator>>(int bits) const { return S::srli_epi32(data, bits); }

    UInt32Vec& operator+=(const UInt32Vec& other) {
        data = S::add_epi32(data, other.data);
        return *this;
    }

    UInt32Vec& operator-=(const UInt32Vec& other) {
        data = S::sub_epi32(data, other.data);
        return *this;
    }

    UInt32Vec& operator*=(const UInt32Vec& other) {
        data = S::mullo_epi32(data, other.data);
        return *this;
    }

    UInt32Vec& operator<<=(int bits) {
        data = S::slli_epi32(data, bits);
        return *this;
    }

    UInt32Vec& operator>>=(int bits) {
        data = S::srli_epi32(data, bits);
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
