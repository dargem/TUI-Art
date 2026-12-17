#ifndef COMPECS_LAMBDA_TRAITS_HPP
#define COMPECS_LAMBDA_TRAITS_HPP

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

// Free and static member functions
template <typename Ret, typename... Args>
struct Disassemble<Ret (*)(Args...)> : Disassemble<Ret (Disassemble<void>::*)(Args...) const> {};

// Decltype the function pointer to the operator() then disassemble
template <typename F>
    requires requires(F f) { &F::operator(); }
using FunctionInfo = Disassemble<decltype(&F::operator())>;

}  // namespace compecs

#endif