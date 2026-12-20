#pragma once

#include <type_traits>

#include "ecs/utils/packs.hpp"

namespace compecs {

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
};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...)> : Disassemble<Ret (Class::*)(Args...) const> {};

// noexcept is part of a function's type, so these need their own specializations
template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) const noexcept>
        : Disassemble<Ret (Class::*)(Args...) const> {};

template <typename Ret, typename Class, typename... Args>
struct Disassemble<Ret (Class::*)(Args...) noexcept> : Disassemble<Ret (Class::*)(Args...) const> {};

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
