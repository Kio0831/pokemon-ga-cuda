#pragma once

#include "evaluator.hpp"

#include <cstdint>

namespace pogo {

class BatchFitnessTable {
public:
    BatchFitnessTable(const Dataset& data, const Evaluator& evaluator);

    int scenario_count() const { return scenario_count_; }
    const std::vector<std::int8_t>& scores() const { return scores_; }
    std::vector<int> encode(const std::vector<Team>& teams) const;

private:
    const Dataset& data_;
    int scenario_count_;
    std::map<int, int> build_indices_;
    std::vector<std::int8_t> scores_;
};

struct BattleCounts {
    int wins;
    int ties;
};

#if defined(__CUDACC__)
__host__ __device__
#endif
inline int scenario_balance(const std::int8_t* scores, const int* team, int scenario, int scenario_count) {
    int balance = 0;
    for (int pos = 0; pos < 3; ++pos) {
        const auto row = static_cast<std::size_t>(team[pos]) * scenario_count + scenario;
        balance += scores[3 * row + pos];
    }
    return balance;
}

} // namespace pogo
