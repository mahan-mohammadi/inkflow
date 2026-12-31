#include "inkflow/sim/CpuFluidSolver.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace inkflow::sim {

CpuFluidSolver::CpuFluidSolver(std::size_t width, std::size_t height)
    : state_(width, height) {}

void CpuFluidSolver::resize(std::size_t width, std::size_t height) {
    state_.resize(width, height);
}

void CpuFluidSolver::reset() {
    state_.reset();
}

void CpuFluidSolver::clearDye() {
    state_.clearDye();
}

void CpuFluidSolver::addForce(float u, float v, float fx, float fy, float radius) {
    injectForce(u, v, fx, fy, radius);
}

void CpuFluidSolver::addDye(float u, float v, float r, float g, float b, float radius) {
    injectDye(u, v, r, g, b, radius);
}

void CpuFluidSolver::injectForce(float u, float v, float fx, float fy, float radius) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3 || radius <= 0.0f) {
        return;
    }

    const float cx = u * static_cast<float>(w - 1);
    const float cy = v * static_cast<float>(h - 1);
    const float rCells = radius * static_cast<float>(std::min(w, h));
    const float invTwoSigma2 = 1.0f / (2.0f * std::max(rCells * rCells, 1e-6f));

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            const float dist2 = dx * dx + dy * dy;
            const float weight = std::exp(-dist2 * invTwoSigma2);
            if (weight > 1e-5f) {
                state_.u.at(x, y) += fx * weight;
                state_.v.at(x, y) += fy * weight;
            }
        }
    }
}

void CpuFluidSolver::injectDye(float u, float v, float r, float g, float b, float radius) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3 || radius <= 0.0f) {
        return;
    }

    const float cx = u * static_cast<float>(w - 1);
    const float cy = v * static_cast<float>(h - 1);
    const float rCells = radius * static_cast<float>(std::min(w, h));
    const float invTwoSigma2 = 1.0f / (2.0f * std::max(rCells * rCells, 1e-6f));

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            const float dist2 = dx * dx + dy * dy;
            const float weight = std::exp(-dist2 * invTwoSigma2);
            if (weight > 1e-5f) {
                state_.dyeR.at(x, y) += r * weight;
                state_.dyeG.at(x, y) += g * weight;
                state_.dyeB.at(x, y) += b * weight;
            }
        }
    }
}

void CpuFluidSolver::step(const SimulationParams& params) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3 || params.dt <= 0.0f) {
        return;
    }

    const float dt = params.dt;

    // 1. Apply vorticity confinement (if enabled)
    if (params.vorticityConfinement > 0.0f) {
        applyVorticityConfinement(dt, params.vorticityConfinement);
    }

    // 2. Diffuse velocity (if viscosity > 0)
    if (params.viscosity > 0.0f) {
        state_.u.swap(state_.uScratch);
        state_.v.swap(state_.vScratch);
        diffuse(state_.u, state_.uScratch, params.viscosity, dt, params.diffusionIterations, BoundaryType::NoSlipX);
        diffuse(state_.v, state_.vScratch, params.viscosity, dt, params.diffusionIterations, BoundaryType::NoSlipY);
    }

    // 3. Project velocity to be divergence-free before advection
    project(params.pressureIterations);

    // 4. Advect velocity (semi-Lagrangian)
    state_.u.swap(state_.uScratch);
    state_.v.swap(state_.vScratch);
    advect(state_.u, state_.uScratch, state_.uScratch, state_.vScratch, dt, BoundaryType::NoSlipX);
    advect(state_.v, state_.vScratch, state_.uScratch, state_.vScratch, dt, BoundaryType::NoSlipY);

    // 5. Project velocity again to enforce incompressibility
    project(params.pressureIterations);

    // 6. Diffuse dye (if diffusion > 0)
    if (params.diffusion > 0.0f) {
        state_.dyeR.swap(state_.dyeRScratch);
        state_.dyeG.swap(state_.dyeGScratch);
        state_.dyeB.swap(state_.dyeBScratch);
        diffuse(state_.dyeR, state_.dyeRScratch, params.diffusion, dt, params.diffusionIterations, BoundaryType::ZeroGradient);
        diffuse(state_.dyeG, state_.dyeGScratch, params.diffusion, dt, params.diffusionIterations, BoundaryType::ZeroGradient);
        diffuse(state_.dyeB, state_.dyeBScratch, params.diffusion, dt, params.diffusionIterations, BoundaryType::ZeroGradient);
    }

    // 7. Advect dye using the divergence-free velocity field
    state_.dyeR.swap(state_.dyeRScratch);
    state_.dyeG.swap(state_.dyeGScratch);
    state_.dyeB.swap(state_.dyeBScratch);
    advect(state_.dyeR, state_.dyeRScratch, state_.u, state_.v, dt, BoundaryType::ZeroGradient);
    advect(state_.dyeG, state_.dyeGScratch, state_.u, state_.v, dt, BoundaryType::ZeroGradient);
    advect(state_.dyeB, state_.dyeBScratch, state_.u, state_.v, dt, BoundaryType::ZeroGradient);
}

void CpuFluidSolver::setCircleObstacle(float cx, float cy, float radius) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3 || radius <= 0.0f) {
        return;
    }
    const float rCells = radius * static_cast<float>(std::min(w, h));
    const float r2 = rCells * rCells;
    const float centerX = cx * static_cast<float>(w - 1);
    const float centerY = cy * static_cast<float>(h - 1);

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            const float dx = static_cast<float>(x) - centerX;
            const float dy = static_cast<float>(y) - centerY;
            if (dx * dx + dy * dy <= r2) {
                state_.solid.at(x, y) = 1;
                state_.u.at(x, y) = 0.0f;
                state_.v.at(x, y) = 0.0f;
            }
        }
    }
}

void CpuFluidSolver::setBoxObstacle(float x0, float y0, float x1, float y1) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3) {
        return;
    }
    const float minX = std::min(x0, x1) * static_cast<float>(w - 1);
    const float maxX = std::max(x0, x1) * static_cast<float>(w - 1);
    const float minY = std::min(y0, y1) * static_cast<float>(h - 1);
    const float maxY = std::max(y0, y1) * static_cast<float>(h - 1);

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            if (fx >= minX && fx <= maxX && fy >= minY && fy <= maxY) {
                state_.solid.at(x, y) = 1;
                state_.u.at(x, y) = 0.0f;
                state_.v.at(x, y) = 0.0f;
            }
        }
    }
}

void CpuFluidSolver::clearObstacles() {
    state_.solid.fill(0);
}

void CpuFluidSolver::computeVorticity(Grid2D<float>& curl) const {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    curl.fill(0.0f);
    if (w < 3 || h < 3) {
        return;
    }

    const float invTwoHx = 0.5f * static_cast<float>(w - 2);
    const float invTwoHy = 0.5f * static_cast<float>(h - 2);

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float dvdx = (state_.v.at(x + 1, y) - state_.v.at(x - 1, y)) * invTwoHx;
            const float dudy = (state_.u.at(x, y + 1) - state_.u.at(x, y - 1)) * invTwoHy;
            curl.at(x, y) = dvdx - dudy;
        }
    }
}

void CpuFluidSolver::applyVorticityConfinement(float dt, float strength) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3 || strength <= 0.0f) {
        return;
    }

    // Reuse pressureScratch to avoid allocating a temporary grid per step.
    Grid2D<float>& curl = state_.pressureScratch;
    computeVorticity(curl);

    const float dx = 1.0f / static_cast<float>(w - 2);
    const float dy = 1.0f / static_cast<float>(h - 2);
    const float eps = 1e-5f;

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float absL = std::abs(curl.at(x - 1, y));
            const float absR = std::abs(curl.at(x + 1, y));
            const float absB = std::abs(curl.at(x, y - 1));
            const float absT = std::abs(curl.at(x, y + 1));

            float nx = (absR - absL) * 0.5f / dx;
            float ny = (absT - absB) * 0.5f / dy;
            const float len = std::sqrt(nx * nx + ny * ny) + eps;
            nx /= len;
            ny /= len;

            const float wVal = curl.at(x, y);
            const float fx = strength * dx * (ny * wVal);
            const float fy = strength * dy * (-nx * wVal);
            state_.u.at(x, y) += dt * fx;
            state_.v.at(x, y) += dt * fy;
        }
    }

    applyBoundaryConditions(state_.u, BoundaryType::NoSlipX);
    applyBoundaryConditions(state_.v, BoundaryType::NoSlipY);
}

void CpuFluidSolver::applyBoundaryConditions(Grid2D<float>& field, BoundaryType type) {
    const std::size_t w = field.width();
    const std::size_t h = field.height();
    if (w < 2 || h < 2) {
        return;
    }

    const float scaleX = (type == BoundaryType::NoSlipX) ? -1.0f : 1.0f;
    const float scaleY = (type == BoundaryType::NoSlipY) ? -1.0f : 1.0f;

    // Top and bottom walls
    for (std::size_t x = 1; x + 1 < w; ++x) {
        field.at(x, 0) = scaleY * field.at(x, 1);
        field.at(x, h - 1) = scaleY * field.at(x, h - 2);
    }

    // Left and right walls
    for (std::size_t y = 1; y + 1 < h; ++y) {
        field.at(0, y) = scaleX * field.at(1, y);
        field.at(w - 1, y) = scaleX * field.at(w - 2, y);
    }

    // Corners
    field.at(0, 0) = 0.5f * (field.at(1, 0) + field.at(0, 1));
    field.at(w - 1, 0) = 0.5f * (field.at(w - 2, 0) + field.at(w - 1, 1));
    field.at(0, h - 1) = 0.5f * (field.at(1, h - 1) + field.at(0, h - 2));
    field.at(w - 1, h - 1) = 0.5f * (field.at(w - 2, h - 1) + field.at(w - 1, h - 2));

    // Solid interior cells
    if (type == BoundaryType::NoSlipX || type == BoundaryType::NoSlipY) {
        for (std::size_t y = 1; y + 1 < h; ++y) {
            for (std::size_t x = 1; x + 1 < w; ++x) {
                if (state_.solid.at(x, y) != 0) {
                    field.at(x, y) = 0.0f;
                }
            }
        }
    }
}

void CpuFluidSolver::diffuse(Grid2D<float>& x, const Grid2D<float>& x0,
                             float diffRate, float dt, int iterations, BoundaryType bc) {
    const std::size_t w = x.width();
    const std::size_t h = x.height();
    const float a = dt * diffRate * static_cast<float>((w - 2) * (h - 2));
    const float invDenom = 1.0f / (1.0f + 4.0f * a);

    // Initialize with x0
    x.buffer() = x0.buffer();

    const int iters = std::max(1, iterations);
    for (int k = 0; k < iters; ++k) {
        for (std::size_t y = 1; y + 1 < h; ++y) {
            for (std::size_t px = 1; px + 1 < w; ++px) {
                if (state_.solid.at(px, y) != 0) {
                    continue;
                }
                const float sum = x.at(px - 1, y) + x.at(px + 1, y) +
                                  x.at(px, y - 1) + x.at(px, y + 1);
                x.at(px, y) = (x0.at(px, y) + a * sum) * invDenom;
            }
        }
        applyBoundaryConditions(x, bc);
    }
}

void CpuFluidSolver::advect(Grid2D<float>& dst, const Grid2D<float>& src,
                            const Grid2D<float>& velX, const Grid2D<float>& velY,
                            float dt, BoundaryType bc) {
    const std::size_t w = dst.width();
    const std::size_t h = dst.height();
    const float scaleX = dt * static_cast<float>(w - 2);
    const float scaleY = dt * static_cast<float>(h - 2);

    const float minPos = 0.5f;
    const float maxPosX = static_cast<float>(w) - 1.5f;
    const float maxPosY = static_cast<float>(h) - 1.5f;

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                dst.at(x, y) = 0.0f;
                continue;
            }
            const float bx = std::clamp(static_cast<float>(x) - scaleX * velX.at(x, y), minPos, maxPosX);
            const float by = std::clamp(static_cast<float>(y) - scaleY * velY.at(x, y), minPos, maxPosY);
            dst.at(x, y) = src.sampleBilinear(bx, by);
        }
    }

    applyBoundaryConditions(dst, bc);
}

void CpuFluidSolver::computeDivergence() {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    const float hx = 1.0f / static_cast<float>(w - 2);
    const float hy = 1.0f / static_cast<float>(h - 2);

    state_.divergence.fill(0.0f);

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float du = (state_.u.at(x + 1, y) - state_.u.at(x - 1, y)) * 0.5f / hx;
            const float dv = (state_.v.at(x, y + 1) - state_.v.at(x, y - 1)) * 0.5f / hy;
            state_.divergence.at(x, y) = du + dv;
        }
    }
}

void CpuFluidSolver::project(int iterations) {
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3) {
        return;
    }

    computeDivergence();

    const float hx = 1.0f / static_cast<float>(w - 2);
    const float hy = 1.0f / static_cast<float>(h - 2);
    const float h2 = hx * hy;

    state_.pressure.fill(0.0f);

    const int iters = std::max(1, iterations);
    for (int k = 0; k < iters; ++k) {
        for (std::size_t y = 1; y + 1 < h; ++y) {
            for (std::size_t x = 1; x + 1 < w; ++x) {
                if (state_.solid.at(x, y) != 0) {
                    continue;
                }
                const float pSum = state_.pressure.at(x - 1, y) + state_.pressure.at(x + 1, y) +
                                   state_.pressure.at(x, y - 1) + state_.pressure.at(x, y + 1);
                state_.pressure.at(x, y) = (pSum - h2 * state_.divergence.at(x, y)) * 0.25f;
            }
        }
        applyBoundaryConditions(state_.pressure, BoundaryType::ZeroGradient);
    }

    // Subtract pressure gradient from velocity
    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float dpdx = (state_.pressure.at(x + 1, y) - state_.pressure.at(x - 1, y)) * 0.5f / hx;
            const float dpdy = (state_.pressure.at(x, y + 1) - state_.pressure.at(x, y - 1)) * 0.5f / hy;
            state_.u.at(x, y) -= dpdx;
            state_.v.at(x, y) -= dpdy;
        }
    }

    applyBoundaryConditions(state_.u, BoundaryType::NoSlipX);
    applyBoundaryConditions(state_.v, BoundaryType::NoSlipY);
}

DivergenceStats CpuFluidSolver::computeDivergenceStats() const noexcept {
    DivergenceStats stats{};
    const std::size_t w = state_.width();
    const std::size_t h = state_.height();
    if (w < 3 || h < 3) {
        return stats;
    }

    const float hx = 1.0f / static_cast<float>(w - 2);
    const float hy = 1.0f / static_cast<float>(h - 2);

    double sumAbs = 0.0;
    std::size_t count = 0;

    for (std::size_t y = 1; y + 1 < h; ++y) {
        for (std::size_t x = 1; x + 1 < w; ++x) {
            if (state_.solid.at(x, y) != 0) {
                continue;
            }
            const float du = (state_.u.at(x + 1, y) - state_.u.at(x - 1, y)) * 0.5f / hx;
            const float dv = (state_.v.at(x, y + 1) - state_.v.at(x, y - 1)) * 0.5f / hy;
            const float absDiv = std::abs(du + dv);
            sumAbs += static_cast<double>(absDiv);
            stats.maxAbs = std::max(stats.maxAbs, absDiv);
            ++count;
        }
    }

    if (count > 0) {
        stats.meanAbs = static_cast<float>(sumAbs / static_cast<double>(count));
    }
    return stats;
}

} // namespace inkflow::sim
