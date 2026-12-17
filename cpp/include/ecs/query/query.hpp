#pragma once

#include <cstddef>
#include <type_traits>

#include "ecs/components/component.hpp"
#include "ecs/lanes/lanes.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/lambda_traits.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

// A query run over lanes of components rather than one entity at a time. It's a class with an
// execute templated on the instruction set, taking its components as Lanes then any resources:
//     struct Integrate {
//         template <typename S>
//         static void execute(Lanes<Pos, S>& pos, const Lanes<Vel, S>& vel, const Dt& dt);
//     };
// The manager runs it with full width lanes, then one entity at a time with simd_traits::Scalar
// for what's left over. Lanes taken by non const reference are stored back to the table
template <typename Q>
concept LaneQuery = requires { &Q::template execute<simd_traits::Scalar>; };

namespace detail {

template <typename T>
struct IsLanesParam : std::bool_constant<IsLanes<std::remove_cvref_t<T>>> {};

template <typename T>
struct IsNotLanesParam : std::bool_constant<!IsLanes<std::remove_cvref_t<T>>> {};

template <typename Pack>
struct DecayPack;

template <typename... Ts>
struct DecayPack<TypePack<Ts...>> {
    using type = TypePack<std::remove_cvref_t<Ts>...>;
};

template <typename LanesPack>
struct LanesComponents;

template <typename... Ls>
struct LanesComponents<TypePack<Ls...>> {
    using type = TypePack<typename std::remove_cvref_t<Ls>::ComponentType...>;
};

// True for every Lanes parameter when all of them are lanes of instruction set S
template <typename LanesPack, typename S>
inline constexpr bool AllLanesOf = false;

template <typename... Ls, typename S>
inline constexpr bool AllLanesOf<TypePack<Ls...>, S> =
    (std::is_same_v<typename std::remove_cvref_t<Ls>::Traits, S> && ...);

// Elements per call, taken from the first lanes. Every lane component is 32 bits so they all match
template <typename LanesPack>
inline constexpr std::size_t LanesWidth = 0;

template <typename L, typename... Ls>
inline constexpr std::size_t LanesWidth<TypePack<L, Ls...>> = std::remove_cvref_t<L>::ELEMENTS;

// A Lanes parameter whose changes are stored back to the table: taken by non const reference
template <typename Param>
inline constexpr bool WritesBack =
    std::is_lvalue_reference_v<Param> && !std::is_const_v<std::remove_reference_t<Param>>;

// The parameters of a lane query's execute for instruction set S
template <LaneQuery Query, typename S>
struct LaneSignature {
    using Params = typename Disassemble<decltype(&Query::template execute<S>)>::ArgPack;
    using LanesParams = PackFilter<IsLanesParam, Params>::Result;
    using OtherParams = PackFilter<IsNotLanesParam, Params>::Result;

    using Components = LanesComponents<LanesParams>::type;
    using Resources = DecayPack<OtherParams>::type;

    static constexpr bool lanesFirst =
        std::is_same_v<Params, typename PackConcat<LanesParams, OtherParams>::type>;
    static constexpr bool allOfS = AllLanesOf<LanesParams, S>;
    static constexpr std::size_t width = LanesWidth<LanesParams>;
};

// Splits a query's parameters into components (read from tables) and resources (given to the
// manager), e.g. [](Pos&, const Vel&, Clock&) has components <Pos, Vel> and resources <Clock>
template <typename Query>
struct QueryInfo {
    using ArgPack = typename FunctionInfo<Query>::DecayedArgPack;
    using Components = PackFilter<IsComponent, ArgPack>::Result;
    using Resources = PackFilter<IsNotComponent, ArgPack>::Result;

    // Every component parameter comes before every resource parameter, i.e. putting the split
    // back together in that order gives the original parameter list
    static constexpr bool componentsFirst =
        std::is_same_v<ArgPack, typename PackConcat<Components, Resources>::type>;

    // Touches no tables, so it runs once per execute rather than once per entity
    static constexpr bool resourceOnly = std::is_same_v<Components, TypePack<>>;

    static constexpr bool isLane = false;
};

// The same split for a lane query, read from its execute's Lanes and other parameters
template <LaneQuery Query>
struct QueryInfo<Query> {
   private:
    using Scalar = LaneSignature<Query, simd_traits::Scalar>;
    using Wide = LaneSignature<Query, simd_traits::Set>;

   public:
    using Components = Scalar::Components;
    using Resources = Scalar::Resources;

    static constexpr bool componentsFirst = Scalar::lanesFirst;
    static constexpr bool resourceOnly = false;
    static constexpr bool isLane = true;

    static_assert(!std::is_same_v<Components, TypePack<>>,
                  "A lane query must take at least one Lanes");
    static_assert(Scalar::allOfS && Wide::allOfS,
                  "A lane query's Lanes must all use the instruction set execute is given");
    static_assert(std::is_same_v<typename PackFilter<IsComponent, Resources>::Result, TypePack<>>,
                  "A lane query takes its components as Lanes<C, S>, not plain components");
    static_assert(IsUniquePackTypes<Components>, "A lane query can only take each component once");
};

// True when no resource only query comes after a query that takes components
template <typename... Qs>
consteval bool resourceOnlyQueriesFirst() {
    // Trailing false so the array isn't empty when there are no queries
    constexpr bool resourceOnly[]{QueryInfo<Qs>::resourceOnly..., false};
    bool seenComponentQuery{};
    for (bool isResourceOnly : resourceOnly) {
        if (isResourceOnly && seenComponentQuery) {
            return false;
        }
        seenComponentQuery = seenComponentQuery || !isResourceOnly;
    }
    return true;
}

}  // namespace detail
}  // namespace compecs
