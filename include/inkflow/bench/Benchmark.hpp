#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace inkflow::bench {

struct FrameMetrics {
    double simTimeMs = 0.0;
    double renderTimeMs = 0.0;
    double fps = 0.0;
    std::size_t width = 0;
    std::size_t height = 0;
    int pressureIterations = 0;
    std::size_t estimatedMemoryBytes = 0;
};

/**
 * Fixed-capacity rolling window average helper for live UI metrics display.
 */
class RollingAverage {
public:
    explicit RollingAverage(std::size_t windowSize = 60);

    void push(double value);
    void clear() noexcept;

    [[nodiscard]] double average() const noexcept;
    [[nodiscard]] double min() const noexcept;
    [[nodiscard]] double max() const noexcept;
    [[nodiscard]] std::size_t count() const noexcept { return count_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return samples_.size(); }

private:
    std::vector<double> samples_;
    std::size_t head_ = 0;
    std::size_t count_ = 0;
    double sum_ = 0.0;
};

struct BenchmarkResult {
    std::size_t width = 0;
    std::size_t height = 0;
    int pressureIterations = 0;
    int steps = 0;

    double meanStepMs = 0.0;
    double minStepMs = 0.0;
    double maxStepMs = 0.0;
    double totalTimeMs = 0.0;
    double estimatedFps = 0.0;

    float meanDivergence = 0.0f;
    float maxDivergence = 0.0f;

    std::size_t estimatedMemoryBytes = 0;
};

/**
 * Estimates CPU memory usage for a 2D fluid solver grid of size (width x height).
 */
[[nodiscard]] std::size_t estimateSolverMemoryBytes(std::size_t width, std::size_t height) noexcept;

/**
 * Runs a reproducible headless benchmark of CpuFluidSolver across all
 * combinations of resolutions and pressure solver iteration counts.
 */
[[nodiscard]] std::vector<BenchmarkResult> runHeadlessBenchmark(
    const std::vector<std::pair<std::size_t, std::size_t>>& resolutions,
    const std::vector<int>& iterations,
    int stepsPerConfig = 60);

/**
 * Exports benchmark results to a reproducible CSV file.
 * Returns true on success, false if the file could not be opened/written.
 */
bool exportCsv(const std::string& path, const std::vector<BenchmarkResult>& results);

/**
 * Formats benchmark results as a Markdown table.
 */
[[nodiscard]] std::string formatMarkdownTable(const std::vector<BenchmarkResult>& results);

} // namespace inkflow::bench
