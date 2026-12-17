#pragma once

#include <type_traits>

#include "ecs/components/component.hpp"
#include "ecs/utils/lambda_traits.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs::detail {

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

}  // namespace compecs::detail
