#pragma once

#include "inkflow/sim/Grid2D.hpp"

#include <cstddef>
#include <cstdint>

namespace inkflow::sim {

/**
 * Complete state buffers for a 2D Eulerian incompressible fluid simulation.
 * All grids share the same dimensions (width x height).
 */
struct FluidState {
    // Velocity components
    Grid2D<float> u;
    Grid2D<float> v;

    // Dye RGB channels
    Grid2D<float> dyeR;
    Grid2D<float> dyeG;
    Grid2D<float> dyeB;

    // Pressure projection fields
    Grid2D<float> pressure;
    Grid2D<float> divergence;

    // Solid obstacle mask (0 = fluid, non-zero = solid)
    Grid2D<std::uint8_t> solid;

    // Scratch buffers for diffusion, advection, and pressure solves
    Grid2D<float> uScratch;
    Grid2D<float> vScratch;
    Grid2D<float> dyeRScratch;
    Grid2D<float> dyeGScratch;
    Grid2D<float> dyeBScratch;
    Grid2D<float> pressureScratch;

    FluidState() = default;

    FluidState(std::size_t width, std::size_t height) {
        resize(width, height);
    }

    [[nodiscard]] std::size_t width() const noexcept { return u.width(); }
    [[nodiscard]] std::size_t height() const noexcept { return u.height(); }

    void resize(std::size_t width, std::size_t height) {
        u.resize(width, height, 0.0f);
        v.resize(width, height, 0.0f);
        dyeR.resize(width, height, 0.0f);
        dyeG.resize(width, height, 0.0f);
        dyeB.resize(width, height, 0.0f);
        pressure.resize(width, height, 0.0f);
        divergence.resize(width, height, 0.0f);
        solid.resize(width, height, 0);

        uScratch.resize(width, height, 0.0f);
        vScratch.resize(width, height, 0.0f);
        dyeRScratch.resize(width, height, 0.0f);
        dyeGScratch.resize(width, height, 0.0f);
        dyeBScratch.resize(width, height, 0.0f);
        pressureScratch.resize(width, height, 0.0f);
    }

    void reset() {
        u.fill(0.0f);
        v.fill(0.0f);
        clearDye();
        pressure.fill(0.0f);
        divergence.fill(0.0f);
        solid.fill(0);

        uScratch.fill(0.0f);
        vScratch.fill(0.0f);
        dyeRScratch.fill(0.0f);
        dyeGScratch.fill(0.0f);
        dyeBScratch.fill(0.0f);
        pressureScratch.fill(0.0f);
    }

    void clearDye() {
        dyeR.fill(0.0f);
        dyeG.fill(0.0f);
        dyeB.fill(0.0f);
        dyeRScratch.fill(0.0f);
        dyeGScratch.fill(0.0f);
        dyeBScratch.fill(0.0f);
    }
};

} // namespace inkflow::sim
