#pragma once

#include <type_traits>

#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

// Extract
template <typename T>
concept HasRequired = requires { typename T::Required; };

template <typename T>
concept HasExcluded = requires { typename T::Excluded; };
template <typename T>
struct Disassemble {
    using type = void;
};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) const> {
    using ReturnType = Ret;
    using ArgPack = TypePack<Args...>;
    using DecayedArgPack = TypePack<std::remove_cvref_t<Args>...>;

   private:
    using DeclaredRequiredPack = typename decltype([] {
        if constexpr (HasRequired<Class>)
            return std::type_identity<typename Class::Required>{};
        else
            return std::type_identity<TypePack<>>{};
    }())::type;

   public:
    // Concatenation of decayed argpack + Required
    using RequiredPack = PackConcat<DecayedArgPack, DeclaredRequiredPack>::type;

    using ExcludedPack = typename decltype([] {
        if constexpr (HasExcluded<Class>)
            return std::type_identity<typename Class::Excluded>{};
        else
            return std::type_identity<TypePack<>>{};
    }())::type;

    static_assert(!IsIntersecting<DecayedArgPack, DeclaredRequiredPack>,
                  "Required repeats a type already taken as an argument, it is already required");
    static_assert(!IsIntersecting<RequiredPack, ExcludedPack>,
                  "Excluded overlaps with Required or the arguments, the query could never match");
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
