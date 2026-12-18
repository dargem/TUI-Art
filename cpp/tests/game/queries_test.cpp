#include <vector>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/components/glyph.hpp"
#include "game/components/motion.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"
#include "game/world.hpp"
#include "gtest/gtest.h"

namespace game {

namespace {
using types::Camera;
using types::Cell;
using types::CellSurface;

constexpr types::RGB WHITE{{255, 255, 255}};

// A world with its resources, the surface already pointed at
struct Fixture {
    Time time;
    Camera camera{0, 0};
    CellSurface surface{20, 10};
    RenderTarget target{&surface};
    World world{time, camera, target};
};

auto pushGlyph(World& world, float x, float y, float vx, float vy, char c = '*') {
    return world.push_entity(X{x}, Y{y}, VX{vx}, VY{vy}, Glyph{{}, c, WHITE, false});
}
}  // namespace

TEST(Time, AdvanceAccumulates) {
    Time time;
    time.advance(0.5f);
    time.advance(0.25f);
    EXPECT_FLOAT_EQ(time.dt, 0.25f);
    EXPECT_DOUBLE_EQ(time.elapsed, 0.75);
    EXPECT_EQ(time.frame, 2u);
}

TEST(GameQueries, IntegrateMovesByVelocityTimesDt) {
    Fixture f;
    // Enough entities to fill full width lanes and leave a scalar remainder
    std::vector<decltype(pushGlyph(f.world, 0, 0, 0, 0))> handles;
    for (int i{}; i < 19; ++i) {
        handles.push_back(pushGlyph(f.world, 1.0f, 2.0f, static_cast<float>(i), 2.0f));
    }

    f.time.advance(0.5f);
    f.world.execute();

    for (int i{}; i < 19; ++i) {
        EXPECT_FLOAT_EQ(f.world.get<X>(handles[i]), 1.0f + i * 0.5f);
        EXPECT_FLOAT_EQ(f.world.get<Y>(handles[i]), 3.0f);
    }
}

TEST(GameQueries, RenderDrawsGlyphOverBackdrop) {
    Fixture f;
    pushGlyph(f.world, 3.7f, 4.2f, 0, 0, '#');

    f.world.execute();

    const Cell drawn = f.surface.getElement({3, 4});
    EXPECT_EQ(drawn.character, '#');
    EXPECT_EQ(drawn.style.fg, WHITE);
    EXPECT_EQ(drawn.style.bg, BACKDROP) << "Glyphs keep the background under them";

    const Cell empty = f.surface.getElement({0, 0});
    EXPECT_EQ(empty.character, ' ');
    EXPECT_EQ(empty.style.bg, BACKDROP);
}

TEST(GameQueries, RenderIsRelativeToCamera) {
    Fixture f;
    f.camera = {10, 5};
    pushGlyph(f.world, 12.0f, 6.0f, 0, 0, '#');

    f.world.execute();

    EXPECT_EQ(f.surface.getElement({2, 1}).character, '#');
}

TEST(GameQueries, WrapKeepsEntitiesInView) {
    Fixture f;
    auto left = pushGlyph(f.world, 0.5f, 0.5f, -1.0f, 0);
    auto down = pushGlyph(f.world, 0.5f, 9.5f, 0, 1.0f);

    f.time.advance(1.0f);
    f.world.execute();

    EXPECT_FLOAT_EQ(f.world.get<X>(left), 19.5f) << "Left off a 20 wide view comes back on the right";
    EXPECT_FLOAT_EQ(f.world.get<Y>(down), 0.5f) << "Off the bottom comes back at the top";
    EXPECT_EQ(f.surface.getElement({19, 0}).character, '*');
}

}  // namespace game
