#pragma once

#include <type_traits>

#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

// A query can declare components an entity must have, or must not have, beyond the ones it takes:
//     struct Q {
//         using Required = TypePack<Tag>;
//         using Excluded = TypePack<Frozen>;
//         void operator()(Pos&);
//     };
template <typename T>
concept HasRequired = requires { typename T::Required; };

template <typename T>
concept HasExcluded = requires { typename T::Excluded; };

// T::Required, or an empty pack when T doesn't declare one
template <typename T>
struct DeclaredRequired {
    using type = TypePack<>;
};

template <HasRequired T>
struct DeclaredRequired<T> {
    static_assert(IsTypePackSoft<typename T::Required>, "Required must be a TypePack");
    using type = typename T::Required;
};

// T::Excluded, or an empty pack when T doesn't declare one
template <typename T>
struct DeclaredExcluded {
    using type = TypePack<>;
};

template <HasExcluded T>
struct DeclaredExcluded<T> {
    static_assert(IsTypePackSoft<typename T::Excluded>, "Excluded must be a TypePack");
    using type = typename T::Excluded;
};

// Extract
template <typename T>
struct Disassemble {
    using type = void;
};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) const> {
    using ReturnType = Ret;
    using ArgPack = TypePack<Args...>;
    using DecayedArgPack = TypePack<std::remove_cvref_t<Args>...>;

    // Just the class's Required, without the args
    using DeclaredRequiredPack = DeclaredRequired<Class>::type;

    // Concatenation of decayed argpack + required
    using RequiredPack = PackConcat<DecayedArgPack, DeclaredRequiredPack>::type;

    using ExcludedPack = DeclaredExcluded<Class>::type;

    static_assert(!IsIntersecting<DecayedArgPack, DeclaredRequiredPack>,
                  "Required repeats a type already taken as an argument, it is already required");
    static_assert(
        !IsIntersecting<RequiredPack, ExcludedPack>,
        "Excluded overlaps with Required or the arguments so the query could never match");
};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...)> : Disassemble<Ret (Class::*)(Args...) const> {};

// noexcept is part of a function's type, so these need their own specializations
template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) const noexcept>
        : Disassemble<Ret (Class::*)(Args...) const> {};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) noexcept> : Disassemble<Ret (Class::*)(Args...) const> {
};

// Free and static member functions
template <typename Ret, typename... Args>
struct Disassemble<Ret (*)(Args...)> : Disassemble<Ret (Disassemble<void>::*)(Args...) const> {};

template <typename Ret, typename... Args>
struct Disassemble<Ret (*)(Args...) noexcept> : Disassemble<Ret (*)(Args...)> {};

// Decltype the function pointer to the operator() then disassemble
template <typename F>
    requires requires(F f) { &F::operator(); }
using FunctionInfo = Disassemble<decltype(&F::operator())>;

}  // namespace compecs
