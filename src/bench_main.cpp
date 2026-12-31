#include "inkflow/bench/Benchmark.hpp"

#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main() {
    const std::vector<std::pair<std::size_t, std::size_t>> resolutions = {
        {64, 64},
        {128, 128},
        {256, 256},
    };
    const std::vector<int> iterations = {20, 40, 80};
    constexpr int kStepsPerConfig = 30;

    std::cout << "Running InkFlow headless CPU fluid benchmarks...\n\n";

    const auto results = inkflow::bench::runHeadlessBenchmark(
        resolutions, iterations, kStepsPerConfig);

    std::cout << inkflow::bench::formatMarkdownTable(results) << '\n';

    const std::string csvPath = "benchmark_results.csv";
    if (inkflow::bench::exportCsv(csvPath, results)) {
        std::cout << "Wrote CSV results to " << csvPath << '\n';
        return 0;
    }

    std::cerr << "Failed to write CSV results to " << csvPath << '\n';
    return 1;
}
