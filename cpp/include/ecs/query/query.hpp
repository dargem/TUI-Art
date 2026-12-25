#pragma once

#include <cstddef>
#include <type_traits>

#include "ecs/archetype/archetype.hpp"
#include "ecs/components/component.hpp"
#include "ecs/lanes/lanes.hpp"
#include "ecs/simd/traits.hpp"
#include "ecs/utils/compositions.hpp"
#include "ecs/utils/lambda_traits.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

// A group of queries run one after another, e.g. Stage<Spawn, Move>. At the end of each stage the
// manager applies the entities queries queued through Commands, so they're in place for the next
template <typename... Queries>
struct Stage {};

namespace detail {

template <typename T>
inline constexpr bool IsScalarLanes = false;

template <typename C>
inline constexpr bool IsScalarLanes<Lanes<C, simd_traits::Scalar>> = true;

// True when the first parameter is scalar Lanes. Keeps a generic lambda like [](auto& x) out of
// LaneQuery, whose operator()<Scalar> exists too but just makes x a simd_traits::Scalar&
template <typename Pack>
inline constexpr bool FirstIsScalarLanes = false;

template <typename P, typename... Ps>
inline constexpr bool FirstIsScalarLanes<TypePack<P, Ps...>> =
    IsScalarLanes<std::remove_cvref_t<P>>;

}  // namespace detail

// A query run over lanes of components rather than one entity at a time. It's a class or lambda
// with an operator() templated on the instruction set, taking its components as Lanes then any
// resources:
//     struct Integrate {
//         template <typename S>
//         static void operator()(Lanes<Pos, S>& pos, const Lanes<Vel, S>& vel, const Dt& dt);
//     };
// or []<typename S>(Lanes<Pos, S>& pos, const Lanes<Vel, S>& vel, const Dt& dt) { ... }.
// The manager runs it with full width lanes, then one entity at a time with simd_traits::Scalar
// for what's left over. Lanes taken by non const reference are stored back to the table
template <typename Q>
concept LaneQuery =
    requires { &Q::template operator()<simd_traits::Scalar>; } &&
    detail::FirstIsScalarLanes<
        typename Disassemble<decltype(&Q::template operator()<simd_traits::Scalar>)>::ArgPack>;

namespace detail {

// A query parameter that's the entity being visited
template <typename T>
struct IsEntityParam : std::is_same<T, Entity> {};

// A query parameter the manager hands over from its resources (or its own Commands)
template <typename T>
struct IsResourceParam : std::bool_constant<!Component<T> && !IsEntityParam<T>::value> {};

template <typename T>
struct IsLanesParam : std::bool_constant<IsLanes<std::remove_cvref_t<T>>> {};

template <typename T>
struct IsNotLanesParam : std::bool_constant<!IsLanes<std::remove_cvref_t<T>>> {};

// True when every type in Pack is a component
template <typename Pack>
inline constexpr bool AllComponents =
    std::is_same_v<typename PackFilter<IsNotComponent, Pack>::Result, TypePack<>>;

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

// The parameters of a lane query's operator() for instruction set S
template <LaneQuery Query, typename S>
struct LaneSignature {
    using Params = typename Disassemble<decltype(&Query::template operator()<S>)>::ArgPack;
    using LanesParams = PackFilter<IsLanesParam, Params>::Result;
    using OtherParams = PackFilter<IsNotLanesParam, Params>::Result;

    using Components = LanesComponents<LanesParams>::type;
    using Resources = DecayPack<OtherParams>::type;

    static constexpr bool lanes_first =
        std::is_same_v<Params, typename PackConcat<LanesParams, OtherParams>::type>;
    static constexpr bool all_of_s = AllLanesOf<LanesParams, S>;
    static constexpr std::size_t width = LanesWidth<LanesParams>;
};

// Splits a query's parameters into components, optionally the Entity being visited, 
// then resources (given to the manager), e.g. [](Pos&, const Vel&, Entity, Clock&) has
// components <Pos, Vel>, takes the entity and has resources <Clock>
template <typename Query>
struct QueryInfo {
    using ArgPack = typename FunctionInfo<Query>::DecayedArgPack;
    using Components = PackFilter<IsComponent, ArgPack>::Result;
    using Entities = PackFilter<IsEntityParam, ArgPack>::Result;
    using Resources = PackFilter<IsResourceParam, ArgPack>::Result;

   private:
    using DeclaredRequiredPack = FunctionInfo<Query>::DeclaredRequiredPack;

   public:
    // What a table must hold for the query to run over it: the components it takes plus its
    // Required, and what it must not hold: its Excluded
    using RequiredComponents = PackConcat<Components, DeclaredRequiredPack>::type;
    using ExcludedComponents = FunctionInfo<Query>::ExcludedPack;

    // Components, then the entity if taken, then resources, i.e. putting the split back together
    // in that order gives the original parameter list
    static constexpr bool components_first =
        std::is_same_v<ArgPack, typename PackConcat<Components, Entities, Resources>::type>;

    // Touches no tables, so it runs once per execute rather than once per entity
    static constexpr bool resource_only = std::is_same_v<Components, TypePack<>>;

    // Given the Entity it's visiting alongside its components
    static constexpr bool takes_entity = std::is_same_v<Entities, TypePack<Entity>>;

    static constexpr bool is_lane = false;

    static_assert(takes_entity || std::is_same_v<Entities, TypePack<>>,
                  "A query can take the Entity at most once");
    static_assert(!takes_entity || !resource_only,
                  "A query taking an Entity must take components, the entity is what owns them");
    static_assert(AllComponents<DeclaredRequiredPack>, "A query's Required must all be components");
    static_assert(AllComponents<ExcludedComponents>, "A query's Excluded must all be components");
    static_assert(!resource_only || (std::is_same_v<DeclaredRequiredPack, TypePack<>> &&
                                     std::is_same_v<ExcludedComponents, TypePack<>>),
                  "A query taking no components runs once, not per entity, so Required and "
                  "Excluded would be ignored");
};

// The same split for a lane query, read from its operator()'s Lanes and other parameters
template <LaneQuery Query>
struct QueryInfo<Query> {
   private:
    using Scalar = LaneSignature<Query, simd_traits::Scalar>;
    using Wide = LaneSignature<Query, simd_traits::Set>;
    using DeclaredRequiredPack = DeclaredRequired<Query>::type;

   public:
    using Components = Scalar::Components;
    using Resources = Scalar::Resources;

    // As for other queries, but the components taken are the ones inside the Lanes
    using RequiredComponents = PackConcat<Components, DeclaredRequiredPack>::type;
    using ExcludedComponents = DeclaredExcluded<Query>::type;

    static constexpr bool components_first = Scalar::lanes_first;
    static constexpr bool resource_only = false;
    static constexpr bool takes_entity = false;
    static constexpr bool is_lane = true;

    static_assert(!std::is_same_v<Components, TypePack<>>,
                  "A lane query must take at least one Lanes");
    static_assert(Scalar::all_of_s && Wide::all_of_s,
                  "A lane query's Lanes must all use the instruction set operator() is given");
    static_assert(std::is_same_v<typename PackFilter<IsComponent, Resources>::Result, TypePack<>>,
                  "A lane query takes its components as Lanes<C, S>, not plain components");
    static_assert(IsUniquePackTypes<Components>, "A lane query can only take each component once");
    static_assert(!OneOfPack<Entity, Resources>, "A lane query can't take an Entity");
    static_assert(AllComponents<DeclaredRequiredPack>, "A query's Required must all be components");
    static_assert(AllComponents<ExcludedComponents>, "A query's Excluded must all be components");
    static_assert(!IsIntersecting<Components, DeclaredRequiredPack>,
                  "Required repeats a component already taken as Lanes, it is already required");
    static_assert(
        !IsIntersecting<RequiredComponents, ExcludedComponents>,
        "Excluded overlaps with Required or the Lanes taken, the query could never match");
};

// True when no resource only query comes after a query that takes components
template <typename... Qs>
consteval bool resource_only_queries_first() {
    // Trailing false so the array isn't empty when there are no queries
    constexpr bool resource_only[]{QueryInfo<Qs>::resource_only..., false};
    bool seen_component_query{};
    for (bool is_resource_only : resource_only) {
        if (is_resource_only && seen_component_query) {
            return false;
        }
        seen_component_query = seen_component_query || !is_resource_only;
    }
    return true;
}

template <typename T>
struct IsStage : std::false_type {};

template <typename... Qs>
struct IsStage<Stage<Qs...>> : std::true_type {};

// The stages a manager's query list makes: the list itself when it's all Stages, else the whole
// list as one stage, so a manager with no Stages works as before
template <typename... Qs>
struct AsStages {
    static_assert((!IsStage<Qs>::value && ...),
                  "List a manager's queries as all Stages or no Stages, not a mix");
    using type = TypePack<Stage<Qs...>>;
};

template <typename... Qs>
    requires(sizeof...(Qs) > 0 && (IsStage<Qs>::value && ...))
struct AsStages<Qs...> {
    using type = TypePack<Qs...>;
};

template <typename S>
struct StageQueries;

template <typename... Qs>
struct StageQueries<Stage<Qs...>> {
    using type = TypePack<Qs...>;
};

// Every query of every stage, in the order they run
template <typename StagesPack>
struct FlattenStages;

template <typename... Ss>
struct FlattenStages<TypePack<Ss...>> {
    using type = PackConcat<typename StageQueries<Ss>::type...>::type;
};

// True when, within each stage, no resource only query comes after a query that takes components
template <typename... Qs>
consteval bool resource_only_queries_first(Stage<Qs...>) {
    return resource_only_queries_first<Qs...>();
}

template <typename... Ss>
consteval bool each_stage_resource_only_first(TypePack<Ss...>) {
    return (resource_only_queries_first(Ss{}) && ...);
}

// True when every query takes its components, then the Entity if it wants it, then resources
template <typename... Qs>
consteval bool all_components_first(TypePack<Qs...>) {
    return (QueryInfo<Qs>::components_first && ...);
}

// True when every resource the queries take is one of Available
template <typename Available, typename... Qs>
consteval bool all_resources_available(TypePack<Qs...>) {
    return (BoundedPacks<typename QueryInfo<Qs>::Resources, Available> && ...);
}

}  // namespace detail
}  // namespace compecs
