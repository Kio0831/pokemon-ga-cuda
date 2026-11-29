#include "batch_fitness.hpp"

#include <limits>
#include <stdexcept>

namespace pogo {

BatchFitnessTable::BatchFitnessTable(const Dataset& data, const Evaluator& evaluator)
    : data_(data) {
    const auto& scenarios = evaluator.scenarios();
    if (scenarios.size() > std::numeric_limits<int>::max() / 2 ||
        data.builds().size() > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("Catalogo o conjunto de escenarios demasiado grande");
    }
    scenario_count_ = static_cast<int>(scenarios.size());
    for (const auto& entry : data.builds()) {
        const auto id = entry.first;
        build_indices_.emplace(id, static_cast<int>(build_indices_.size()));
        for (const auto& scenario : scenarios) {
            for (std::size_t pos = 0; pos < scenario.rival.size(); ++pos) {
                const auto result = evaluator.duel(id, scenario.rival[pos].build_id, scenario.shields[pos]);
                scores_.push_back(static_cast<std::int8_t>(static_cast<int>(result) - 1));
            }
        }
    }
}

std::vector<int> BatchFitnessTable::encode(const std::vector<Team>& teams) const {
    std::vector<int> encoded;
    encoded.reserve(teams.size() * Team{}.size());
    for (const auto& team : teams) {
        if (!data_.is_valid(team)) {
            throw std::invalid_argument("Equipo invalido antes de evaluar en lote");
        }
        for (const auto& gene : team) {
            encoded.push_back(build_indices_.at(gene.build_id));
        }
    }
    return encoded;
}

} // namespace pogo
