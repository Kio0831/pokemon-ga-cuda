#pragma once

#include "evaluator.hpp"

#include <cstdint>
#include <functional>

namespace pogo {

struct GaOptions {
    std::size_t budget;
    std::uint32_t seed;
    std::size_t population = 1000;
    std::size_t tournament = 3;
    double crossover = 0.80;
    double mutation = 0.05;
    std::size_t elites = 2;
    std::size_t generations = 100;
};

struct GenerationStats {
    std::size_t generation;
    std::size_t population;
    std::size_t evaluations;
    double best_fitness;
    double mean_fitness;
    double elapsed_ms;
};

struct GaResult {
    SearchResult best;
    std::vector<GenerationStats> history;
};

using BatchEvaluator = std::function<std::vector<Fitness>(const std::vector<Team>&)>;

GaResult run_ga(const Dataset& data, const BatchEvaluator& evaluate, const GaOptions& options);
GaResult run_ga_cpu(const Dataset& data, const Evaluator& evaluator, const GaOptions& options);

} // namespace pogo
