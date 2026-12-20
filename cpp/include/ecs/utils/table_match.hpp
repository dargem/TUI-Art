#pragma once

#include <cstddef>
#include <type_traits>

#include "ecs/utils/compositions.hpp"
#include "ecs/utils/packs.hpp"

namespace compecs {

namespace detail {
// How many of the tables hold exactly the components in CsPack, in any order
template <typename CsPack, typename... Tables>
inline constexpr std::size_t MatchingTableCount =
    (std::size_t{0} + ... +
     static_cast<std::size_t>(IsPermutationPacks<CsPack, typename Tables::ComponentTypePack>));

// Index of the first table holding exactly the components in CsPack, in any order
template <typename CsPack, typename... Tables>
consteval std::size_t matching_table_index() {
    constexpr bool matches[]{IsPermutationPacks<CsPack, typename Tables::ComponentTypePack>...,
                             false};
    std::size_t i{};
    while (!matches[i]) {
        ++i;
    }
    return i;
}

// Index of Table among Tables, which must hold it exactly once
template <typename Table, typename... Tables>
consteval std::size_t table_index() {
    constexpr bool matches[]{std::is_same_v<Table, Tables>..., false};
    std::size_t i{};
    while (!matches[i]) {
        ++i;
    }
    return i;
}
}  // namespace detail

// True when exactly one of the tables can hold an entity made of the components in CsPack.
// Zero means no table has that archetype, two or more means it's ambiguous which to use
template <typename CsPack, typename... Tables>
concept HasOneMatchingTable = detail::MatchingTableCount<CsPack, Tables...> == 1;

// True when Table appears exactly once among Tables, so a handle to it names one table
template <typename Table, typename... Tables>
concept OneOfTables = (std::is_same_v<Table, Tables> + ... + 0) == 1;

}  // namespace compecs
