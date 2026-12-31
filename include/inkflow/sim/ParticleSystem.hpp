#pragma once

#include "inkflow/sim/FluidState.hpp"

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace inkflow::sim {

/**
 * Passive Lagrangian tracer particle advected by the fluid velocity field.
 * Positions are stored in normalized [0, 1] domain coordinates.
 */
struct TracerParticle {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float maxAge = 5.0f;
};

/**
 * Lightweight CPU tracer particle system for visualizing fluid streamlines.
 */
class ParticleSystem {
public:
    explicit ParticleSystem(std::size_t count = 1024, std::uint32_t seed = 42);

    void setCount(std::size_t count);
    [[nodiscard]] std::size_t count() const noexcept { return particles_.size(); }

    void setMaxLifetime(float seconds) noexcept { maxLifetime_ = seconds; }
    [[nodiscard]] float maxLifetime() const noexcept { return maxLifetime_; }

    void reset(const FluidState* state = nullptr);
    void update(const FluidState& state, float dt);

    [[nodiscard]] const std::vector<TracerParticle>& particles() const noexcept { return particles_; }

private:
    void respawn(TracerParticle& p, const FluidState* state);

    std::vector<TracerParticle> particles_;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> dist01_{0.02f, 0.98f};
    std::uniform_real_distribution<float> distAge_{0.5f, 1.0f};
    float maxLifetime_ = 6.0f;
};

} // namespace inkflow::sim
