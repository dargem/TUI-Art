#pragma once

#include <compare>
#include <concepts>
#include <type_traits>

namespace compecs {

// A component is any type declaring a component_tag member type, e.g.
//     struct Pos {
//         using component_tag = void;
//         float value{};
//         bool operator==(const Pos&) const = default;  // only if it needs comparing
//     };
// A member type rather than a base class keeps components plain aggregates, so Pos{7.0f} works,
// and nothing is compared unless the component asks for it
// A simple utility for creating basic components, e.g. To have a archetype hold 2 doubles for
// something like x and y pos they cannot both be doubles since an archetype can't have multiple of
// the same type. A type alias does not solve this since its just an alias not a different type. So
// this allows creating a simple component like a X component that works like a given type (double)
// Constructors can be inherited with: using BasicComponent::BasicComponent; C++ doesn't by default
template <typename Tag, typename T>
class BasicComponent {
   public:
    using component_tag = void;
    using ValueType = T;

    BasicComponent(T val) : val{val} {}
    BasicComponent() : val{T{}} {}
    // No operator T() const as well, it would be ambiguous with const T& when reading a const one
    operator T&() { return val; }
    operator const T&() const { return val; }
    // Returns a comparison category object
    auto operator<=>(const BasicComponent&) const = default;
    bool operator==(const BasicComponent&) const = default;

    friend auto operator<=>(const BasicComponent& lhs, const T& rhs)
        requires std::three_way_comparable<T>
    {
        return lhs.val <=> rhs;
    }

    friend auto operator<=>(const T& lhs, const BasicComponent& rhs)
        requires std::three_way_comparable<T>
    {
        return lhs <=> rhs.val;
    }

    friend bool operator==(const BasicComponent& lhs, const T& rhs)
        requires std::equality_comparable<T>
    {
        return lhs.val == rhs;
    }

    friend bool operator==(const T& lhs, const BasicComponent& rhs)
        requires std::equality_comparable<T>
    {
        return lhs == rhs.val;
    }

   private:
    T val;
};

template <typename T>
concept Component = requires { typename std::remove_cvref_t<T>::component_tag; };

template <typename T>
struct IsComponent : std::bool_constant<Component<T>> {};

template <typename T>
struct IsNotComponent : std::bool_constant<!Component<T>> {};

}  // namespace compecs