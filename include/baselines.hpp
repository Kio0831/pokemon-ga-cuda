#pragma once

#include "evaluator.hpp"

#include <cstdint>

namespace pogo {

enum class Baseline { random, greedy, greedy_local };

SearchResult run_baseline(const Dataset& data, const Evaluator& evaluator, Baseline method,
                          std::size_t budget, std::uint32_t seed);

} // namespace pogo
