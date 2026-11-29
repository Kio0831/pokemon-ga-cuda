#include "baselines.hpp"
#include "team_sampling.hpp"

#include <random>
#include <stdexcept>

namespace pogo {
namespace {

using Builds = std::vector<const Build*>;

struct Candidate {
    Team team;
    Fitness fitness;
};

struct EvaluationBudget {
    const Evaluator& evaluator;
    std::size_t limit;
    SearchResult best;

    bool available() const { return best.evaluations < limit; }

    Candidate score(const Team& team) {
        if (!available()) {
            throw std::logic_error("Presupuesto agotado");
        }
        const auto fitness = evaluator.evaluate(team);
        if (best.evaluations == 0 || fitness.points() > best.fitness.points()) {
            best.best = team;
            best.fitness = fitness;
        }
        ++best.evaluations;
        return {team, fitness};
    }
};

bool contains_other_species(const Team& team, std::size_t position, int species_id) {
    for (std::size_t i = 0; i < team.size(); ++i) {
        if (i != position && team[i].species_id == species_id) {
            return true;
        }
    }
    return false;
}

void scan_position(const Candidate& current, std::size_t pos, const Builds& builds,
                   EvaluationBudget& budget, Candidate& best_neighbor) {
    Team proposal = current.team;
    for (const auto* build : builds) {
        if (!budget.available()) {
            break;
        }
        if (build->id == current.team[pos].build_id ||
            contains_other_species(current.team, pos, build->species_id)) {
            continue;
        }
        proposal[pos] = {build->species_id, build->id, static_cast<Role>(pos)};
        const auto neighbor = budget.score(proposal);
        if (neighbor.fitness.points() > best_neighbor.fitness.points()) {
            best_neighbor = neighbor;
        }
    }
}

Candidate greedy_sweep(Candidate current, const Builds& builds, EvaluationBudget& budget) {
    for (std::size_t pos = 0; pos < current.team.size() && budget.available(); ++pos) {
        auto best = current;
        scan_position(current, pos, builds, budget, best);
        current = best;
    }
    return current;
}

void improve_locally(Candidate current, const Builds& builds, EvaluationBudget& budget) {
    while (budget.available()) {
        auto best = current;
        for (std::size_t pos = 0; pos < current.team.size() && budget.available(); ++pos) {
            scan_position(current, pos, builds, budget, best);
        }
        if (best.fitness.points() == current.fitness.points()) {
            return;
        }
        current = best;
    }
}

} // namespace

Team draw_team(const std::vector<const Build*>& builds, std::mt19937& rng) {
    // Draw uniformly over complete ordered teams by rejecting repeated species.
    std::uniform_int_distribution<std::size_t> pick(0, builds.size() - 1);
    Team team{};
    do {
        for (std::size_t pos = 0; pos < team.size(); ++pos) {
            const auto& build = *builds[pick(rng)];
            team[pos] = {build.species_id, build.id, static_cast<Role>(pos)};
        }
    } while (team[0].species_id == team[1].species_id ||
             team[0].species_id == team[2].species_id ||
             team[1].species_id == team[2].species_id);
    return team;
}

SearchResult run_baseline(const Dataset& data, const Evaluator& evaluator, Baseline method,
                          std::size_t budget, std::uint32_t seed) {
    if (budget == 0) {
        throw std::invalid_argument("El presupuesto de evaluaciones debe ser positivo");
    }
    Builds builds;
    for (const auto& entry : data.builds()) {
        builds.push_back(&entry.second);
    }
    std::mt19937 rng(seed);
    EvaluationBudget evaluation{evaluator, budget, {}};

    while (evaluation.available()) {
        auto current = evaluation.score(draw_team(builds, rng));
        if (method != Baseline::random) {
            current = greedy_sweep(current, builds, evaluation);
        }
        if (method == Baseline::greedy_local) {
            improve_locally(current, builds, evaluation);
        }
    }
    return evaluation.best;
}

} // namespace pogo
