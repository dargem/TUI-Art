#pragma once

#include "ecs/components/component.hpp"

namespace game {

// XYZ position classes
struct X : compecs::BasicComponent<X, float> {
    using BasicComponent::BasicComponent;
};

struct Y : compecs::BasicComponent<Y, float> {
    using BasicComponent::BasicComponent;
};

struct Z : compecs::BasicComponent<Z, float> {
    using BasicComponent::BasicComponent;
};

// XYZ velocity classes
struct VX : compecs::BasicComponent<VX, float> {
    using BasicComponent::BasicComponent;
};

struct VY : compecs::BasicComponent<VY, float> {
    using BasicComponent::BasicComponent;
};

struct VZ : compecs::BasicComponent<VZ, float> {
    using BasicComponent::BasicComponent;
};

// XYZ acceleration classes
struct AX : compecs::BasicComponent<AX, float> {
    using BasicComponent::BasicComponent;
};

struct AY : compecs::BasicComponent<AY, float> {
    using BasicComponent::BasicComponent;
};

struct AZ : compecs::BasicComponent<AZ, float> {
    using BasicComponent::BasicComponent;
};

}  // namespace game