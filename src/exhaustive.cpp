#include "evaluator.hpp"

namespace pogo {

SearchResult exhaustive(const Dataset& data, const Evaluator& evaluator) {
    SearchResult result;
    for (const auto& [first_id, first] : data.builds()) {
        for (const auto& [second_id, second] : data.builds()) {
            if (first.species_id == second.species_id) {
                continue;
            }
            for (const auto& [third_id, third] : data.builds()) {
                if (third.species_id == first.species_id || third.species_id == second.species_id) {
                    continue;
                }
                const Team team{{{first.species_id, first_id, Role::lead},
                                 {second.species_id, second_id, Role::safe_switch},
                                 {third.species_id, third_id, Role::closer}}};
                const auto fitness = evaluator.evaluate(team);
                if (result.evaluations == 0 || fitness.points() > result.fitness.points()) {
                    result.best = team;
                    result.fitness = fitness;
                }
                ++result.evaluations;
            }
        }
    }
    return result;
}

} // namespace pogo
