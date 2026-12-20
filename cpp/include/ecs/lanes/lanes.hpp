#pragma once

#include <concepts>
#include <cstdint>
#include <type_traits>

#include "ecs/components/component.hpp"
#include "ecs/simd/float_vec.hpp"
#include "ecs/simd/int_vec.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/simd/uint_vec.hpp"

namespace compecs {

namespace detail {
// The vector type for a component's value type. Undefined for anything else
template <typename T, typename S>
struct VecFor;

template <typename S>
struct VecFor<float, S> {
    using type = FloatVec<S>;
};

template <typename S>
struct VecFor<int32_t, S> {
    using type = Int32Vec<S>;
};

template <typename S>
struct VecFor<uint32_t, S> {
    using type = UInt32Vec<S>;
};
}  // namespace detail

// A component SIMD queries can load in lanes: a single float, int32_t or uint32_t, as a
// BasicComponent is, e.g. struct Pos : BasicComponent<Pos, float> {}. It must be laid out exactly
// as its value, so a column of them can be loaded as if it were a column of values
template <typename C>
concept LaneComponent =
    Component<C> && requires { typename C::ValueType; } &&
    (std::same_as<typename C::ValueType, float> || std::same_as<typename C::ValueType, int32_t> ||
     std::same_as<typename C::ValueType, uint32_t>) &&
    sizeof(C) == sizeof(typename C::ValueType) && std::is_standard_layout_v<C> &&
    std::is_trivially_copyable_v<C>;

// ELEMENTS consecutive C components of a column, held as one SIMD register of instruction set S
// (one element with simd_traits::Scalar). It is a FloatVec, Int32Vec or UInt32Vec, matching C's
// value type, so lanes of different components can be mixed in the same math, e.g.
//     pos += vel * FloatVec<S>::splat(dt);
// The math returns that plain vector type, which can be assigned back to a Lanes.
template <LaneComponent C, typename S = simd_traits::Set>
class Lanes : public detail::VecFor<typename C::ValueType, S>::type {
   public:
    using Vec = typename detail::VecFor<typename C::ValueType, S>::type;
    using ComponentType = C;
    using Traits = S;

    // Loads ELEMENTS components from first onwards. first must be aligned to Vec::BYTES
    explicit Lanes(const C* first) : Vec(as_values(first)) {}

    explicit Lanes(const Vec& vec) : Vec(vec) {}

    Lanes& operator=(const Vec& vec) {
        Vec::operator=(vec);
        return *this;
    }

    // Writes the lanes over ELEMENTS components from first onwards. first must be aligned to
    // Vec::BYTES. Hides Vec::store so lanes can only be stored back to their own component
    void store(C* first) const { Vec::store(as_values(first)); }

   private:
    // A LaneComponent is standard layout with its value as its only member, so a pointer to it is
    // also a pointer to its value
    static const C::ValueType* as_values(const C* components) {
        return reinterpret_cast<const C::ValueType*>(components);
    }

    static C::ValueType* as_values(C* components) {
        return reinterpret_cast<C::ValueType*>(components);
    }
};

// True for any Lanes, so a query's parameters can be checked for which are lanes
template <typename T>
inline constexpr bool IsLanes = false;

template <typename C, typename S>
inline constexpr bool IsLanes<Lanes<C, S>> = true;

}  // namespace compecs
