#include "inkflow/bench/Benchmark.hpp"

#include "inkflow/sim/CpuFluidSolver.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace inkflow::bench {

RollingAverage::RollingAverage(std::size_t windowSize)
    : samples_(std::max<std::size_t>(1, windowSize), 0.0) {}

void RollingAverage::push(double value) {
    if (count_ == samples_.size()) {
        sum_ -= samples_[head_];
    } else {
        ++count_;
    }

    samples_[head_] = value;
    sum_ += value;
    head_ = (head_ + 1) % samples_.size();
}

void RollingAverage::clear() noexcept {
    std::fill(samples_.begin(), samples_.end(), 0.0);
    head_ = 0;
    count_ = 0;
    sum_ = 0.0;
}

double RollingAverage::average() const noexcept {
    return count_ > 0 ? (sum_ / static_cast<double>(count_)) : 0.0;
}

double RollingAverage::min() const noexcept {
    if (count_ == 0) {
        return 0.0;
    }
    double m = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count_; ++i) {
        m = std::min(m, samples_[i]);
    }
    return m;
}

double RollingAverage::max() const noexcept {
    if (count_ == 0) {
        return 0.0;
    }
    double m = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count_; ++i) {
        m = std::max(m, samples_[i]);
    }
    return m;
}

std::size_t estimateSolverMemoryBytes(std::size_t width, std::size_t height) noexcept {
    // FluidState typically holds velocity (u, v, uPrev, vPrev), pressure (p, pPrev),
    // divergence, dye RGB (r, g, b, rPrev, gPrev, bPrev), and solid mask (~14 float fields).
    constexpr std::size_t kApproxFieldCount = 14;
    return width * height * kApproxFieldCount * sizeof(float);
}

std::vector<BenchmarkResult> runHeadlessBenchmark(
    const std::vector<std::pair<std::size_t, std::size_t>>& resolutions,
    const std::vector<int>& iterations,
    int stepsPerConfig) {
    using Clock = std::chrono::steady_clock;

    std::vector<BenchmarkResult> results;
    results.reserve(resolutions.size() * iterations.size());

    const int steps = std::max(1, stepsPerConfig);

    for (const auto& [w, h] : resolutions) {
        for (int iters : iterations) {
            sim::CpuFluidSolver solver(w, h);
            sim::SimulationParams params{};
            params.dt = 1.0f / 60.0f;
            params.viscosity = 0.0001f;
            params.diffusion = 0.0f;
            params.pressureIterations = std::max(1, iters);
            params.diffusionIterations = 20;

            // Deterministic initial impulse so results are reproducible across runs.
            solver.addForce(0.35f, 0.50f, 120.0f, 20.0f, 0.08f);
            solver.addForce(0.65f, 0.50f, -120.0f, -20.0f, 0.08f);
            solver.addDye(0.35f, 0.50f, 1.0f, 0.35f, 0.1f, 0.08f);
            solver.addDye(0.65f, 0.50f, 0.1f, 0.65f, 1.0f, 0.08f);

            // Single warmup step to avoid first-touch cache bias.
            solver.step(params);

            double totalMs = 0.0;
            double minMs = std::numeric_limits<double>::infinity();
            double maxMs = 0.0;
            double sumMeanDiv = 0.0;
            float peakMaxDiv = 0.0f;

            for (int s = 0; s < steps; ++s) {
                // Periodic deterministic forcing.
                const float phase = static_cast<float>(s) * 0.1f;
                solver.addForce(0.5f + 0.15f * std::cos(phase),
                                0.5f + 0.15f * std::sin(phase),
                                -40.0f * std::sin(phase),
                                40.0f * std::cos(phase),
                                0.06f);

                const auto t0 = Clock::now();
                solver.step(params);
                const auto t1 = Clock::now();

                const double stepMs =
                    std::chrono::duration<double, std::milli>(t1 - t0).count();
                totalMs += stepMs;
                minMs = std::min(minMs, stepMs);
                maxMs = std::max(maxMs, stepMs);

                const sim::DivergenceStats div = solver.computeDivergenceStats();
                sumMeanDiv += static_cast<double>(div.meanAbs);
                peakMaxDiv = std::max(peakMaxDiv, div.maxAbs);
            }

            BenchmarkResult r{};
            r.width = w;
            r.height = h;
            r.pressureIterations = params.pressureIterations;
            r.steps = steps;
            r.totalTimeMs = totalMs;
            r.meanStepMs = totalMs / static_cast<double>(steps);
            r.minStepMs = minMs;
            r.maxStepMs = maxMs;
            r.estimatedFps = r.meanStepMs > 0.0 ? (1000.0 / r.meanStepMs) : 0.0;
            r.meanDivergence = static_cast<float>(sumMeanDiv / static_cast<double>(steps));
            r.maxDivergence = peakMaxDiv;
            r.estimatedMemoryBytes = estimateSolverMemoryBytes(w, h);
            results.push_back(r);
        }
    }

    return results;
}

bool exportCsv(const std::string& path, const std::vector<BenchmarkResult>& results) {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "width,height,pressure_iterations,steps,mean_step_ms,min_step_ms,max_step_ms,"
           "total_time_ms,estimated_fps,mean_divergence,max_divergence,estimated_memory_bytes\n";

    out << std::fixed << std::setprecision(4);
    for (const auto& r : results) {
        out << r.width << ','
            << r.height << ','
            << r.pressureIterations << ','
            << r.steps << ','
            << r.meanStepMs << ','
            << r.minStepMs << ','
            << r.maxStepMs << ','
            << r.totalTimeMs << ','
            << r.estimatedFps << ','
            << std::scientific << std::setprecision(6)
            << r.meanDivergence << ','
            << r.maxDivergence << ','
            << std::fixed << std::setprecision(4)
            << r.estimatedMemoryBytes << '\n';
    }

    return out.good();
}

std::string formatMarkdownTable(const std::vector<BenchmarkResult>& results) {
    std::ostringstream oss;
    oss << "| Resolution | Iters | Steps | Mean (ms) | Min (ms) | Max (ms) | FPS | Mean Div | Max Div | Mem (KB) |\n";
    oss << "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n";

    for (const auto& r : results) {
        oss << "| " << r.width << "x" << r.height
            << " | " << r.pressureIterations
            << " | " << r.steps
            << " | " << std::fixed << std::setprecision(3) << r.meanStepMs
            << " | " << std::fixed << std::setprecision(3) << r.minStepMs
            << " | " << std::fixed << std::setprecision(3) << r.maxStepMs
            << " | " << std::fixed << std::setprecision(1) << r.estimatedFps
            << " | " << std::scientific << std::setprecision(2) << r.meanDivergence
            << " | " << std::scientific << std::setprecision(2) << r.maxDivergence
            << " | " << std::fixed << std::setprecision(1)
            << (static_cast<double>(r.estimatedMemoryBytes) / 1024.0)
            << " |\n";
    }

    return oss.str();
}

} // namespace inkflow::bench
