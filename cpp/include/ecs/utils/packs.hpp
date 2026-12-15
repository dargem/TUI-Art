#ifndef COMPECS_PACKS_HPP
#define COMPECS_PACKS_HPP

#include <tuple>
#include <type_traits>

namespace compecs {

template <typename... Ts>
struct TypePack {};

namespace detail {
// Plain true/false trait, false for anything that isn't a TypePack
template <typename T>
struct IsTypePackImpl : std::false_type {};

// This will capture if it is a type pack due to higher specificity
template <typename... Ts>
struct IsTypePackImpl<TypePack<Ts...>> : std::true_type {};

// Same check but a non TypePack is a compile error instead of false.
// Calling ::value type trait forces full instantiation, SFINAE only catches error in immediate
// context so the parameter substitution itself, once evaluating the members its past that
// point. So this hard fails if it isn't a type pack which is wanted.
template <typename T>
struct RequireTypePackImpl : std::true_type {
    static_assert(IsTypePackImpl<T>::value, "This is not a TypePack");
};
}  // namespace detail

// Hard check: true for a TypePack, compile error for anything else.
// Use where being handed a non TypePack is always a mistake.
template <typename T>
concept IsTypePack = detail::RequireTypePackImpl<T>::value;

// Soft check: true for a TypePack, false for anything else.
// Use where a non TypePack is allowed, e.g. choosing between overloads.
template <typename T>
concept IsTypePackSoft = detail::IsTypePackImpl<T>::value;

template <template <typename> typename F, typename T>
    requires(std::convertible_to<decltype(F<T>::value), bool>)
struct PackFilter {
    static_assert(false, "PackFilter called without a pack");
};

namespace detail {

template <typename... T>
struct PackConcat {
    static_assert(false, "PackConcat called without packs");
};

// Concatenating nothing gives an empty pack, e.g. filtering an empty pack
template <>
struct PackConcat<> {
    using type = TypePack<>;
};

template <typename... Ts>
struct PackConcat<TypePack<Ts...>> {
    using type = TypePack<Ts...>;
};

template <typename... Ts, typename... Us, typename... Rest>
struct PackConcat<TypePack<Ts...>, TypePack<Us...>, Rest...> {
    using type = PackConcat<TypePack<Ts..., Us...>, Rest...>::type;
};

}  // namespace detail

template <template <typename> typename F, typename... Ts>
    requires(std::convertible_to<decltype(F<Ts>::value), bool> && ...)
struct PackFilter<F, TypePack<Ts...>> {
    using Result =
        detail::PackConcat<std::conditional_t<F<Ts>::value, TypePack<Ts>, TypePack<>>...>::type;
};

template <typename T>
struct PackConvert {
    static_assert(false, "PackConvert called without using a pack");
};

template <typename... Ts>
struct PackConvert<TypePack<Ts...>> {
    using Tuple = std::tuple<Ts...>;
};

}  // namespace compecs

#endif