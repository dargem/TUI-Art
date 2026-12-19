#include "core/surface.hpp"

#include <gtest/gtest.h>

#include "core/types.hpp"

using types::Cell;
using types::CellSurface;
using types::PIXEL_ROWS_PER_CELL;
using types::PixelSurface;
using types::RGB;

namespace {
constexpr RGB RED{{255, 0, 0}};
constexpr RGB BLUE{{0, 0, 255}};
}  // namespace

TEST(SurfaceTest, PixelSurfaceStartsBlank) {
    const PixelSurface pixels{4, 6};
    EXPECT_EQ(pixels.getElement({3, 5}), RGB{}) << "A new pixel surface should be all black";
}

TEST(SurfaceTest, PixelWritesOverwrite) {
    PixelSurface pixels{2, 2};
    pixels.writeElement(RED, {1, 0});
    pixels.writeElement(BLUE, {1, 0});
    EXPECT_EQ(pixels.getElement({1, 0}), BLUE) << "Pixels overwrite rather than blend";
}

TEST(SurfaceTest, PackHalfBlocksTopIsForeground) {
    PixelSurface pixels{3, 2 * PIXEL_ROWS_PER_CELL};
    CellSurface cells{3, 2};

    // y up, so in cell row 1 pixel row 3 is the top half and pixel row 2 the bottom
    pixels.writeElement(RED, {2, 3});
    pixels.writeElement(BLUE, {2, 2});
    // and in cell row 0 pixel row 1 is the top, pixel row 0 the bottom
    pixels.writeElement(BLUE, {0, 1});
    pixels.writeElement(RED, {0, 0});

    types::packHalfBlocks(pixels, cells);

    const Cell upper = cells.getElement({2, 1});
    EXPECT_EQ(upper.style.fg, RED) << "The top pixel should be the foreground";
    EXPECT_EQ(upper.style.bg, BLUE) << "The bottom pixel should be the background";

    const Cell lower = cells.getElement({0, 0});
    EXPECT_EQ(lower.style.fg, BLUE);
    EXPECT_EQ(lower.style.bg, RED);

    const Cell untouched = cells.getElement({1, 1});
    EXPECT_EQ(untouched.style.fg, RGB{});
    EXPECT_EQ(untouched.style.bg, RGB{});
}

TEST(SurfaceTest, PackHalfBlocksOverwritesEveryCell) {
    PixelSurface pixels{2, PIXEL_ROWS_PER_CELL};
    CellSurface cells{2, 1};

    Cell stale{};
    stale.style.fg = RED;
    stale.style.bg = RED;
    cells.writeElement(stale, {1, 0});

    types::packHalfBlocks(pixels, cells);
    EXPECT_EQ(cells.getElement({1, 0}), Cell{}) << "Packing replaces whatever the cells held";
}
