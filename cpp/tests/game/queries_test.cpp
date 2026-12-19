#include <vector>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "game/components/dot.hpp"
#include "game/components/motion.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"
#include "game/world.hpp"
#include "gtest/gtest.h"

namespace game {

namespace {
using types::Camera;
using types::PixelSurface;
using types::RGB;

constexpr types::RGB WHITE{{255, 255, 255}};

// A world with its resources, drawing to a 20 by 10 pixel surface
struct Fixture {
    Time time;
    Camera camera{0, 0};
    RenderTarget target{PixelSurface{20, 10}};
    World world{time, camera, target};
};

auto pushDot(World& world, float x, float y, float vx, float vy) {
    return world.push_entity(X{x}, Y{y}, VX{vx}, VY{vy}, Dot{{}, WHITE});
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

TEST(RenderTarget, ResizeOnlyReplacesOnChange) {
    RenderTarget target{PixelSurface{4, 4}};
    target.surface.writeElement(WHITE, {1, 1});

    target.resize(4, 4);
    EXPECT_EQ(target.surface.getElement({1, 1}), WHITE) << "Same size keeps the pixels";

    target.resize(6, 2);
    EXPECT_EQ(target.surface.width, 6u);
    EXPECT_EQ(target.surface.height, 2u);
    EXPECT_EQ(target.surface.getElement({1, 1}), RGB{}) << "A new size starts blank";
}

TEST(GameQueries, IntegrateMovesByVelocityTimesDt) {
    Fixture f;
    // Enough entities to fill full width lanes and leave a scalar remainder
    std::vector<decltype(pushDot(f.world, 0, 0, 0, 0))> handles;
    for (int i{}; i < 19; ++i) {
        handles.push_back(pushDot(f.world, 1.0f, 2.0f, static_cast<float>(i), 2.0f));
    }

    f.time.advance(0.5f);
    f.world.execute();

    for (int i{}; i < 19; ++i) {
        EXPECT_FLOAT_EQ(f.world.get<X>(handles[i]), 1.0f + i * 0.5f);
        EXPECT_FLOAT_EQ(f.world.get<Y>(handles[i]), 3.0f);
    }
}

TEST(GameQueries, RenderDrawsDotOverBackdrop) {
    Fixture f;
    pushDot(f.world, 3.7f, 4.2f, 0, 0);

    f.world.execute();

    EXPECT_EQ(f.target.surface.getElement({3, 4}), WHITE);
    EXPECT_EQ(f.target.surface.getElement({0, 0}), BACKDROP) << "Undrawn pixels are the backdrop";
}

TEST(GameQueries, RenderIsRelativeToCamera) {
    Fixture f;
    f.camera = {10, 5};
    pushDot(f.world, 12.0f, 6.0f, 0, 0);

    f.world.execute();

    EXPECT_EQ(f.target.surface.getElement({2, 1}), WHITE);
}

TEST(GameQueries, WrapKeepsEntitiesInView) {
    Fixture f;
    auto left = pushDot(f.world, 0.5f, 0.5f, -1.0f, 0);
    auto down = pushDot(f.world, 0.5f, 9.5f, 0, 1.0f);

    f.time.advance(1.0f);
    f.world.execute();

    EXPECT_FLOAT_EQ(f.world.get<X>(left), 19.5f) << "Left off a 20 wide view comes back on the right";
    EXPECT_FLOAT_EQ(f.world.get<Y>(down), 0.5f) << "Off the bottom comes back at the top";
    EXPECT_EQ(f.target.surface.getElement({19, 0}), WHITE);
}

}  // namespace game
