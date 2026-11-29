#include "ga.hpp"
#include "team_sampling.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <stdexcept>
#include <utility>

namespace pogo {
namespace {

using Clock = std::chrono::steady_clock;

struct Individual {
    Team team;
    Fitness fitness;
};

bool fitter(const Individual& left, const Individual& right) {
    return left.fitness.points() > right.fitness.points();
}

bool probability(double value) {
    return value >= 0.0 && value <= 1.0;
}

const Team& tournament(const std::vector<Individual>& population, std::size_t size, std::mt19937& rng) {
    std::uniform_int_distribution<std::size_t> sample(0, population.size() - 1);
    const Individual* best = &population[sample(rng)];
    for (std::size_t draw = 1; draw < size; ++draw) {
        const auto& candidate = population[sample(rng)];
        if (fitter(candidate, *best)) {
            best = &candidate;
        }
    }
    return best->team;
}

void mutate(Team& team, std::size_t pos, bool change_species,
            const std::vector<const Build*>& builds, std::mt19937& rng) {
    auto& gene = team[pos];
    std::vector<const Build*> alternatives;
    for (const auto* build : builds) {
        if (change_species) {
            const auto occupied = std::any_of(team.begin(), team.end(), [build](const Gene& member) {
                return member.species_id == build->species_id;
            });
            if (!occupied) {
                alternatives.push_back(build);
            }
        } else if (build->species_id == gene.species_id && build->id != gene.build_id) {
            alternatives.push_back(build);
        }
    }
    if (!alternatives.empty()) {
        std::uniform_int_distribution<std::size_t> choose(0, alternatives.size() - 1);
        const auto& replacement = *alternatives[choose(rng)];
        gene.species_id = replacement.species_id;
        gene.build_id = replacement.id;
    }
}

void score_batch(const BatchEvaluator& evaluate, const std::vector<Team>& batch,
                 std::vector<Individual>& population, SearchResult& best) {
    const auto scores = evaluate(batch);
    if (scores.size() != batch.size()) {
        throw std::logic_error("El evaluador devolvio un numero incorrecto de resultados");
    }
    for (std::size_t i = 0; i < batch.size(); ++i) {
        if (best.evaluations == 0 || scores[i].points() > best.fitness.points()) {
            best.best = batch[i];
            best.fitness = scores[i];
        }
        ++best.evaluations;
        population.push_back({batch[i], scores[i]});
    }
}

void record_generation(GaResult& result, const std::vector<Individual>& population, Clock::time_point start) {
    double sum = 0.0;
    for (const auto& individual : population) {
        sum += individual.fitness.average();
    }
    result.history.push_back({result.history.size(), population.size(), result.best.evaluations,
        result.best.fitness.average(), sum / population.size(),
        std::chrono::duration<double, std::milli>(Clock::now() - start).count()});
}

} // namespace

GaResult run_ga(const Dataset& data, const BatchEvaluator& evaluate, const GaOptions& options) {
    if (options.budget == 0 || options.population < 2 || options.tournament == 0 ||
        options.elites >= options.population || !probability(options.crossover) ||
        !probability(options.mutation)) {
        throw std::invalid_argument("Configuracion genetica invalida");
    }

    std::vector<const Build*> builds;
    for (const auto& entry : data.builds()) {
        builds.push_back(&entry.second);
    }

    std::mt19937 rng(options.seed);
    std::bernoulli_distribution crossover(options.crossover);
    std::bernoulli_distribution mutation(options.mutation);
    std::bernoulli_distribution coin(0.5);

    GaResult result{};
    std::vector<Individual> population;
    std::vector<Team> batch;
    const auto initial_size = std::min(options.population, options.budget);
    batch.reserve(initial_size);
    population.reserve(initial_size);
    auto start = Clock::now();
    for (std::size_t i = 0; i < initial_size; ++i) {
        batch.push_back(draw_team(builds, rng));
    }
    score_batch(evaluate, batch, population, result.best);
    record_generation(result, population, start);

    while (result.history.size() <= options.generations && result.best.evaluations < options.budget) {
        start = Clock::now();
        const auto begin = population.begin();
        const auto elites_end = begin + options.elites;
        std::partial_sort(begin, elites_end, population.end(), fitter);
        const auto children = std::min(options.population - options.elites,
                                      options.budget - result.best.evaluations);
        batch.clear();
        for (std::size_t i = 0; i < children; ++i) {
            auto child = tournament(population, options.tournament, rng);
            if (crossover(rng)) {
                const auto& second = tournament(population, options.tournament, rng);
                for (std::size_t pos = 0; pos < child.size(); ++pos) {
                    if (coin(rng)) {
                        child[pos] = second[pos];
                    }
                }
            }
            data.repair(child);
            for (std::size_t pos = 0; pos < child.size(); ++pos) {
                if (mutation(rng)) {
                    mutate(child, pos, coin(rng), builds, rng);
                }
            }
            batch.push_back(child);
        }
        population.resize(options.elites);
        score_batch(evaluate, batch, population, result.best);
        record_generation(result, population, start);
    }
    return result;
}

GaResult run_ga_cpu(const Dataset& data, const Evaluator& evaluator, const GaOptions& options) {
    const auto evaluate = [&evaluator](const std::vector<Team>& batch) {
        std::vector<Fitness> scores;
        scores.reserve(batch.size());
        for (const auto& team : batch) {
            scores.push_back(evaluator.evaluate(team));
        }
        return scores;
    };
    return run_ga(data, evaluate, options);
}

} // namespace pogo
