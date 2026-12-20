#include <vector>

#include "core/surface.hpp"
#include "core/types.hpp"
#include "ecs/archetype/archetype.hpp"
#include "ecs/manager/manager.hpp"
#include "ecs/utils/packs.hpp"
#include "game/components/motion.hpp"
#include "game/queries/motion.hpp"
#include "game/queries/render.hpp"
#include "game/resources/render_target.hpp"
#include "game/resources/time.hpp"
#include "gtest/gtest.h"

namespace game {

namespace {
using types::PixelSurface;
using types::RGB;

constexpr RGB WHITE{{255, 255, 255}};

// Just motion, nothing in the game's world moves yet
using MotionWorld =
    compecs::Manager<compecs::TypePack<compecs::ArchetypeTable<X, Y, VX, VY>>,
                     compecs::TypePack<Integrate>, compecs::TypePack<Time>>;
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
    target.surface.write_element(WHITE, {1, 1});

    target.resize(4, 4);
    EXPECT_EQ(target.surface.get_element({1, 1}), WHITE) << "Same size keeps the pixels";

    target.resize(6, 2);
    EXPECT_EQ(target.surface.width, 6u);
    EXPECT_EQ(target.surface.height, 2u);
    EXPECT_EQ(target.surface.get_element({1, 1}), RGB{}) << "A new size starts blank";
}

TEST(GameQueries, IntegrateMovesByVelocityTimesDt) {
    Time time;
    MotionWorld world{time};
    // Enough entities to fill full width lanes and leave a scalar remainder
    std::vector<decltype(world.push_entity(X{}, Y{}, VX{}, VY{}))> handles;
    for (int i{}; i < 19; ++i) {
        handles.push_back(world.push_entity(X{1.0f}, Y{2.0f}, VX{static_cast<float>(i)}, VY{2.0f}));
    }

    time.advance(0.5f);
    world.execute();

    for (int i{}; i < 19; ++i) {
        EXPECT_FLOAT_EQ(world.get<X>(handles[i]), 1.0f + i * 0.5f);
        EXPECT_FLOAT_EQ(world.get<Y>(handles[i]), 3.0f);
    }
}

TEST(GameQueries, ClearFillsWithBackdrop) {
    RenderTarget target{PixelSurface{3, 3}};
    target.surface.write_element(WHITE, {2, 2});
    ClearSurface{}(target);
    EXPECT_EQ(target.surface.get_element({2, 2}), BACKDROP);
}

}  // namespace game
