#include "inkflow/sim/CpuFluidSolver.hpp"
#include "inkflow/sim/Grid2D.hpp"

#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <string>

namespace {

using inkflow::sim::CpuFluidSolver;
using inkflow::sim::DivergenceStats;
using inkflow::sim::Grid2D;
using inkflow::sim::SimulationParams;

int g_failures = 0;
int g_testsRun = 0;

bool approxEqual(float a, float b, float eps = 1e-4f) {
    return std::abs(a - b) <= eps;
}

void check(bool condition, const std::string& label) {
    if (!condition) {
        std::cerr << "  FAIL: " << label << "\n";
        ++g_failures;
    }
}

void runTest(const std::string& name, bool (*fn)()) {
    ++g_testsRun;
    std::cout << "[TEST] " << name << "\n";
    const int before = g_failures;
    const bool ok = fn();
    if (!ok || g_failures != before) {
        if (ok && g_failures == before) {
            ++g_failures;
        }
        std::cout << "[FAIL] " << name << "\n\n";
    } else {
        std::cout << "[PASS] " << name << "\n\n";
    }
}

bool hasNonFinite(const Grid2D<float>& grid) {
    for (float val : grid.buffer()) {
        if (!std::isfinite(val)) {
            return true;
        }
    }
    return false;
}

double totalDyeMass(const CpuFluidSolver& solver) {
    const auto& s = solver.state();
    double sum = 0.0;
    const std::size_t w = s.width();
    const std::size_t h = s.height();
    for (std::size_t y = 0; y < h; ++y) {
        for (std::size_t x = 0; x < w; ++x) {
            sum += static_cast<double>(s.dyeR.at(x, y));
            sum += static_cast<double>(s.dyeG.at(x, y));
            sum += static_cast<double>(s.dyeB.at(x, y));
        }
    }
    return sum;
}

// 1. Grid indexing & clamped bilinear interpolation
bool testGridAndBilinear() {
    Grid2D<float> grid(4, 3, 0.0f);
    check(grid.width() == 4, "width == 4");
    check(grid.height() == 3, "height == 3");
    check(grid.size() == 12, "size == 12");

    // Populate with linear function f(x, y) = 2*x + 5*y
    for (std::size_t y = 0; y < grid.height(); ++y) {
        for (std::size_t x = 0; x < grid.width(); ++x) {
            grid.at(x, y) = 2.0f * static_cast<float>(x) + 5.0f * static_cast<float>(y);
        }
    }

    // Exact node lookup & row-major layout check
    check(approxEqual(grid.data()[2 * 4 + 3], 2.0f * 3.0f + 5.0f * 2.0f), "row-major index (3, 2)");

    // Bilinear interpolation of a linear function should be exact
    check(approxEqual(grid.sampleBilinear(1.5f, 1.25f), 2.0f * 1.5f + 5.0f * 1.25f),
          "bilinear interior (1.5, 1.25)");
    check(approxEqual(grid.sampleBilinear(0.2f, 1.8f), 2.0f * 0.2f + 5.0f * 1.8f),
          "bilinear interior (0.2, 1.8)");

    // Clamping outside bounds
    check(approxEqual(grid.sampleBilinear(-5.0f, -3.0f), grid.at(0, 0)),
          "bilinear clamp low (-5, -3)");
    check(approxEqual(grid.sampleBilinear(100.0f, 50.0f), grid.at(3, 2)),
          "bilinear clamp high (100, 50)");
    check(approxEqual(grid.sampleBilinear(-1.0f, 1.5f), 5.0f * 1.5f),
          "bilinear clamp left edge");

    return true;
}

// 2. Boundary conditions (solid cells zeroed, outer walls reflected for no-slip)
bool testBoundaryConditions() {
    constexpr std::size_t N = 32;
    CpuFluidSolver solver(N, N);
    auto& s = solver.state();

    // Place a solid obstacle in the interior
    for (std::size_t y = 14; y < 18; ++y) {
        for (std::size_t x = 14; x < 18; ++x) {
            s.solid.at(x, y) = 1;
        }
    }

    // Inject velocity everywhere
    for (std::size_t y = 0; y < N; ++y) {
        for (std::size_t x = 0; x < N; ++x) {
            s.u.at(x, y) = 1.0f;
            s.v.at(x, y) = 1.0f;
        }
    }

    SimulationParams params;
    params.dt = 1.0f / 60.0f;
    params.viscosity = 0.0f;
    params.diffusion = 0.0f;
    params.pressureIterations = 20;
    solver.step(params);

    // Solid cells must have strictly zero velocity
    for (std::size_t y = 14; y < 18; ++y) {
        for (std::size_t x = 14; x < 18; ++x) {
            check(s.u.at(x, y) == 0.0f && s.v.at(x, y) == 0.0f,
                  "solid cell velocity zeroed");
        }
    }

    // Outer walls must reflect normal velocity (wall-face average == 0)
    for (std::size_t y = 1; y + 1 < N; ++y) {
        check(approxEqual(s.u.at(0, y), -s.u.at(1, y), 1e-5f), "left wall no-slip u");
        check(approxEqual(s.u.at(N - 1, y), -s.u.at(N - 2, y), 1e-5f), "right wall no-slip u");
    }
    for (std::size_t x = 1; x + 1 < N; ++x) {
        check(approxEqual(s.v.at(x, 0), -s.v.at(x, 1), 1e-5f), "bottom wall no-slip v");
        check(approxEqual(s.v.at(x, N - 1), -s.v.at(x, N - 2), 1e-5f), "top wall no-slip v");
    }

    return true;
}

// 3. Advection behavior (dye moves in the direction of a positive uniform velocity)
bool testAdvectionDirection() {
    constexpr std::size_t N = 64;
    CpuFluidSolver solver(N, N);
    auto& s = solver.state();

    // Place a localized dye blob slightly left of center
    solver.addDye(0.35f, 0.5f, 1.0f, 0.0f, 0.0f, 0.05f);

    // Helper to compute x-centroid of red dye
    auto centroidX = [&]() {
        double num = 0.0;
        double den = 0.0;
        for (std::size_t y = 1; y + 1 < N; ++y) {
            for (std::size_t x = 1; x + 1 < N; ++x) {
                const double val = static_cast<double>(s.dyeR.at(x, y));
                num += val * static_cast<double>(x);
                den += val;
            }
        }
        return (den > 0.0) ? (num / den) : 0.0;
    };

    const double xBefore = centroidX();

    // Set a positive x-velocity in the interior and step
    SimulationParams params;
    params.dt = 1.0f / 60.0f;
    params.viscosity = 0.0f;
    params.diffusion = 0.0f;
    params.pressureIterations = 40;

    for (int i = 0; i < 10; ++i) {
        solver.addForce(0.35f, 0.5f, 0.4f, 0.0f, 0.2f);
        solver.step(params);
    }

    const double xAfter = centroidX();
    std::cout << std::fixed << std::setprecision(3)
              << "  dye centroid X: before=" << xBefore << " after=" << xAfter << "\n";
    check(xAfter > xBefore + 1.0, "dye moved in +X direction");

    return true;
}

// 4. Divergence computation on a known linear velocity field
bool testDivergenceLinearField() {
    constexpr std::size_t N = 32;
    CpuFluidSolver solver(N, N);
    auto& s = solver.state();

    // u(x, y) = a * x, v(x, y) = b * y
    // With hx = 1/(N-2), hy = 1/(N-2), discrete central difference gives:
    //   du/dx = a * (N - 2), dv/dy = b * (N - 2)
    constexpr float a = 0.05f;
    constexpr float b = -0.02f;
    const float expectedDiv = (a + b) * static_cast<float>(N - 2);

    for (std::size_t y = 0; y < N; ++y) {
        for (std::size_t x = 0; x < N; ++x) {
            s.u.at(x, y) = a * static_cast<float>(x);
            s.v.at(x, y) = b * static_cast<float>(y);
        }
    }

    const DivergenceStats stats = solver.computeDivergenceStats();
    std::cout << std::fixed << std::setprecision(5)
              << "  linear field div: expected=" << expectedDiv
              << " meanAbs=" << stats.meanAbs
              << " maxAbs=" << stats.maxAbs << "\n";

    check(approxEqual(stats.meanAbs, std::abs(expectedDiv), 1e-3f),
          "meanAbs matches expected linear divergence");
    check(approxEqual(stats.maxAbs, std::abs(expectedDiv), 1e-3f),
          "maxAbs matches expected linear divergence");

    return true;
}

// 5. Pressure projection significantly reduces divergence
bool testPressureProjection() {
    constexpr std::size_t N = 64;
    CpuFluidSolver solver(N, N);

    // Inject strong localized forces to create a divergent velocity field
    solver.addForce(0.5f, 0.5f, 1.5f, -0.8f, 0.08f);
    solver.addForce(0.3f, 0.6f, -1.0f, 1.2f, 0.06f);

    const DivergenceStats before = solver.computeDivergenceStats();

    SimulationParams params;
    params.dt = 1.0f / 60.0f;
    params.viscosity = 0.0f;
    params.diffusion = 0.0f;
    params.pressureIterations = 60;
    solver.step(params);

    const DivergenceStats after = solver.computeDivergenceStats();

    std::cout << std::fixed << std::setprecision(5)
              << "  div before: meanAbs=" << before.meanAbs << " maxAbs=" << before.maxAbs << "\n"
              << "  div after:  meanAbs=" << after.meanAbs << " maxAbs=" << after.maxAbs << "\n";

    check(before.maxAbs > 1.0f, "initial field has substantial divergence");
    check(after.meanAbs < before.meanAbs * 0.30f, "meanAbs divergence reduced by >70%");
    check(after.maxAbs < before.maxAbs * 0.5f, "maxAbs divergence reduced by >50%");

    return true;
}

// 6. Dye conservation behavior (bounded and nearly conserved with zero diffusion)
bool testDyeConservation() {
    constexpr std::size_t N = 64;
    CpuFluidSolver solver(N, N);

    solver.addDye(0.5f, 0.5f, 1.0f, 0.5f, 0.25f, 0.06f);
    solver.addForce(0.5f, 0.5f, 0.2f, 0.1f, 0.08f);

    const double initialMass = totalDyeMass(solver);

    SimulationParams params;
    params.dt = 1.0f / 60.0f;
    params.viscosity = 0.0001f;
    params.diffusion = 0.0f;
    params.pressureIterations = 40;

    for (int i = 0; i < 30; ++i) {
        solver.step(params);
    }

    const double finalMass = totalDyeMass(solver);
    const double ratio = (initialMass > 0.0) ? (finalMass / initialMass) : 0.0;

    std::cout << std::fixed << std::setprecision(4)
              << "  dye mass: initial=" << initialMass
              << " final=" << finalMass
              << " ratio=" << ratio << "\n";

    check(initialMass > 0.0, "initial dye mass > 0");
    check(finalMass >= 0.0, "final dye mass non-negative");
    check(ratio > 0.85 && ratio < 1.15, "dye mass conserved within 15%");

    return true;
}

// 7. Multi-resolution stability (32x32, 64x64, 128x128) with no NaNs/Infs
bool testMultiResolutionStability() {
    constexpr std::size_t resolutions[] = {32, 64, 128};

    SimulationParams params;
    params.dt = 1.0f / 60.0f;
    params.viscosity = 0.0001f;
    params.diffusion = 0.00005f;
    params.pressureIterations = 30;
    params.diffusionIterations = 10;

    for (std::size_t res : resolutions) {
        CpuFluidSolver solver(res, res);
        solver.addDye(0.5f, 0.5f, 0.8f, 0.2f, 1.0f, 0.08f);
        solver.addForce(0.5f, 0.5f, 0.6f, -0.4f, 0.08f);

        for (int i = 0; i < 20; ++i) {
            solver.step(params);
        }

        const auto& s = solver.state();
        const bool clean = !hasNonFinite(s.u) &&
                           !hasNonFinite(s.v) &&
                           !hasNonFinite(s.dyeR) &&
                           !hasNonFinite(s.dyeG) &&
                           !hasNonFinite(s.dyeB) &&
                           !hasNonFinite(s.pressure) &&
                           !hasNonFinite(s.divergence);
        const DivergenceStats stats = solver.computeDivergenceStats();

        std::cout << "  " << res << "x" << res
                  << ": finite=" << (clean ? "yes" : "no")
                  << " meanAbsDiv=" << std::fixed << std::setprecision(5) << stats.meanAbs
                  << " maxAbsDiv=" << stats.maxAbs << "\n";

        check(clean, "no NaN/Inf at resolution " + std::to_string(res));
    }

    return true;
}

} // namespace

int main() {
    runTest("Grid2D Indexing & Clamped Bilinear Interpolation", testGridAndBilinear);
    runTest("Boundary Conditions (No-Slip & Solid Mask)", testBoundaryConditions);
    runTest("Advection Direction", testAdvectionDirection);
    runTest("Divergence Computation (Linear Field)", testDivergenceLinearField);
    runTest("Pressure Projection Divergence Reduction", testPressureProjection);
    runTest("Dye Mass Conservation", testDyeConservation);
    runTest("Multi-Resolution Stability (32/64/128)", testMultiResolutionStability);

    std::cout << "Summary: " << g_testsRun << " tests run, " << g_failures << " failures.\n";
    return (g_failures == 0) ? 0 : 1;
}
