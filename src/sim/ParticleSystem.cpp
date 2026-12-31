#include "inkflow/sim/ParticleSystem.hpp"

#include <algorithm>
#include <cstddef>

namespace inkflow::sim {

ParticleSystem::ParticleSystem(std::size_t count, std::uint32_t seed)
    : rng_(seed) {
    particles_.resize(count);
    reset(nullptr);
}

void ParticleSystem::setCount(std::size_t count) {
    const std::size_t oldCount = particles_.size();
    particles_.resize(count);
    for (std::size_t i = oldCount; i < count; ++i) {
        respawn(particles_[i], nullptr);
    }
}

void ParticleSystem::reset(const FluidState* state) {
    for (auto& p : particles_) {
        respawn(p, state);
        // Stagger initial ages so particles don't all expire on the same frame
        p.age = dist01_(rng_) * p.maxAge;
    }
}

void ParticleSystem::respawn(TracerParticle& p, const FluidState* state) {
    constexpr int kMaxTries = 8;
    for (int attempt = 0; attempt < kMaxTries; ++attempt) {
        const float x = dist01_(rng_);
        const float y = dist01_(rng_);
        if (state != nullptr && state->width() > 2 && state->height() > 2) {
            const auto ix = static_cast<std::size_t>(std::clamp(x * static_cast<float>(state->width() - 1),
                                                                0.0f, static_cast<float>(state->width() - 1)));
            const auto iy = static_cast<std::size_t>(std::clamp(y * static_cast<float>(state->height() - 1),
                                                                0.0f, static_cast<float>(state->height() - 1)));
            if (state->solid.at(ix, iy) != 0) {
                continue;
            }
        }
        p.x = x;
        p.y = y;
        p.age = 0.0f;
        p.maxAge = maxLifetime_ * distAge_(rng_);
        return;
    }

    p.x = dist01_(rng_);
    p.y = dist01_(rng_);
    p.age = 0.0f;
    p.maxAge = maxLifetime_ * distAge_(rng_);
}

void ParticleSystem::update(const FluidState& state, float dt) {
    const std::size_t w = state.width();
    const std::size_t h = state.height();
    if (w < 3 || h < 3 || dt <= 0.0f) {
        return;
    }

    const float maxX = static_cast<float>(w - 1);
    const float maxY = static_cast<float>(h - 1);

    for (auto& p : particles_) {
        p.age += dt;
        if (p.age >= p.maxAge) {
            respawn(p, &state);
            continue;
        }

        const float gx = p.x * maxX;
        const float gy = p.y * maxY;
        const float vx = state.u.sampleBilinear(gx, gy);
        const float vy = state.v.sampleBilinear(gx, gy);

        p.x += vx * dt;
        p.y += vy * dt;

        // Respawn on domain boundary or inside a solid obstacle
        if (p.x <= 0.01f || p.x >= 0.99f || p.y <= 0.01f || p.y >= 0.99f) {
            respawn(p, &state);
            continue;
        }

        const auto ix = static_cast<std::size_t>(std::clamp(p.x * maxX, 0.0f, maxX));
        const auto iy = static_cast<std::size_t>(std::clamp(p.y * maxY, 0.0f, maxY));
        if (state.solid.at(ix, iy) != 0) {
            respawn(p, &state);
        }
    }
}

} // namespace inkflow::sim
