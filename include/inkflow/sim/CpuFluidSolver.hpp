#pragma once

#include "inkflow/sim/FluidState.hpp"
#include "inkflow/sim/ISimulationBackend.hpp"

#include <cstddef>
#include <string_view>

namespace inkflow::sim {

struct DivergenceStats {
    float meanAbs = 0.0f;
    float maxAbs = 0.0f;
};

/**
 * CPU reference implementation of a 2D incompressible Eulerian fluid solver
 * based on Jos Stam's Stable Fluids algorithm.
 */
class CpuFluidSolver final : public ISimulationBackend {
public:
    enum class BoundaryType {
        ZeroGradient, // Pressure, dye
        NoSlipX,      // Velocity X component (negated at left/right walls, zeroed at solid)
        NoSlipY       // Velocity Y component (negated at top/bottom walls, zeroed at solid)
    };

    CpuFluidSolver(std::size_t width, std::size_t height);

    // ISimulationBackend
    [[nodiscard]] std::string_view name() const noexcept override { return "CPU Stable Fluids"; }
    [[nodiscard]] std::size_t width() const noexcept override { return state_.width(); }
    [[nodiscard]] std::size_t height() const noexcept override { return state_.height(); }

    void resize(std::size_t width, std::size_t height) override;
    void reset() override;
    void step(const SimulationParams& params) override;

    void addForce(float u, float v, float fx, float fy, float radius) override;
    void addDye(float u, float v, float r, float g, float b, float radius) override;

    // Additional helpers
    void clearDye();
    void injectForce(float u, float v, float fx, float fy, float radius);
    void injectDye(float u, float v, float r, float g, float b, float radius);

    // Obstacle helpers (normalized [0, 1] coordinates)
    void setCircleObstacle(float cx, float cy, float radius);
    void setBoxObstacle(float x0, float y0, float x1, float y1);
    void clearObstacles();

    [[nodiscard]] const FluidState& state() const noexcept { return state_; }
    [[nodiscard]] FluidState& state() noexcept { return state_; }

    [[nodiscard]] DivergenceStats computeDivergenceStats() const noexcept;

private:
    void applyBoundaryConditions(Grid2D<float>& field, BoundaryType type);
    void diffuse(Grid2D<float>& x, const Grid2D<float>& x0,
                 float diffRate, float dt, int iterations, BoundaryType bc);
    void advect(Grid2D<float>& dst, const Grid2D<float>& src,
                const Grid2D<float>& velX, const Grid2D<float>& velY,
                float dt, BoundaryType bc);
    void computeDivergence();
    void project(int iterations);
    void computeVorticity(Grid2D<float>& curl) const;
    void applyVorticityConfinement(float dt, float strength);

    FluidState state_;
};

} // namespace inkflow::sim
