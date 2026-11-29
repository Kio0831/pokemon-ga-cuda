#pragma once

#include "dataset.hpp"

namespace pogo {

enum class Outcome : int { loss = 0, tie = 1, win = 2 };

struct Scenario {
    Team rival;
    std::array<int, 3> shields;
};

struct Fitness {
    int wins = 0;
    int ties = 0;
    int losses = 0;

    int points() const { return 2 * wins + ties; }
    double average() const;
};

std::vector<Scenario> small_scenarios(const Dataset& data);
std::vector<Scenario> evaluation_scenarios(const Dataset& data);

class Evaluator {
public:
    Evaluator(const Dataset& data, std::vector<Scenario> scenarios);
    const std::vector<Scenario>& scenarios() const { return scenarios_; }
    Outcome duel(int candidate, int rival, int shields) const;
    Fitness evaluate(const Team& team) const;

private:
    const Dataset& data_;
    std::vector<Scenario> scenarios_;
    std::map<int, std::size_t> index_;
    std::map<int, std::size_t> rival_index_;
    std::vector<std::array<Outcome, 3>> duels_;
};

struct SearchResult {
    Team best{};
    Fitness fitness{};
    std::size_t evaluations = 0;
};

SearchResult exhaustive(const Dataset& data, const Evaluator& evaluator);

} // namespace pogo
