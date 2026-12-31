#pragma once

#include <cstddef>
#include <string_view>

namespace inkflow::sim {

struct SimulationParams {
    float dt = 1.0f / 60.0f;
    float viscosity = 0.0001f;
    float diffusion = 0.0f;
    float vorticityConfinement = 0.0f;
    int pressureIterations = 40;
    int diffusionIterations = 20;
};

/**
 * Backend-independent interface for 2D Eulerian fluid solvers.
 * Implemented first by a CPU reference solver (Milestone 2) and later
 * by an OpenGL FBO ping-pong GPU backend (Milestone 7).
 */
class ISimulationBackend {
public:
    virtual ~ISimulationBackend() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    [[nodiscard]] virtual std::size_t width() const noexcept = 0;
    [[nodiscard]] virtual std::size_t height() const noexcept = 0;

    virtual void resize(std::size_t width, std::size_t height) = 0;
    virtual void reset() = 0;
    virtual void step(const SimulationParams& params) = 0;

    virtual void addForce(float u, float v, float fx, float fy, float radius) = 0;
    virtual void addDye(float u, float v, float r, float g, float b, float radius) = 0;
};

} // namespace inkflow::sim
