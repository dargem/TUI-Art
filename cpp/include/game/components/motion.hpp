#pragma once

#include "ecs/components/component.hpp"

// XYZ position classes
class X : compecs::BasicComponent<X, float> {
    using BasicComponent::BasicComponent;
};

class Y : compecs::BasicComponent<Y, float> {
    using BasicComponent::BasicComponent;
};

class Z : compecs::BasicComponent<Z, float> {
    using BasicComponent::BasicComponent;
};

// XYZ velocity classes
class VX : compecs::BasicComponent<VX, float> {
    using BasicComponent::BasicComponent;
};

class VY : compecs::BasicComponent<VY, float> {
    using BasicComponent::BasicComponent;
};

class VZ : compecs::BasicComponent<VZ, float> {
    using BasicComponent::BasicComponent;
};

// XYZ acceleration classes
class AX : compecs::BasicComponent<AX, float> {
    using BasicComponent::BasicComponent;
};

class AY : compecs::BasicComponent<AY, float> {
    using BasicComponent::BasicComponent;
};

class AZ : compecs::BasicComponent<AZ, float> {
    using BasicComponent::BasicComponent;
};