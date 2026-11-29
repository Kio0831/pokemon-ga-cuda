#include "evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pogo {
namespace {

struct Fighter {
    const Species& species;
    const Move& fast;
    std::array<const Move*, 2> charged;
    double attack;
    double defense;
    int hp;
};

Fighter make_fighter(const Dataset& data, const Build& build) {
    const auto& species = data.species().at(build.species_id);
    const double cpm = data.level_cpm(build.level_x2);
    std::array<const Move*, 2> charged{};
    for (std::size_t i = 0; i < charged.size(); ++i) {
        if (build.charged_move_ids[i] != no_move) {
            charged[i] = &data.moves().at(build.charged_move_ids[i]);
        }
    }
    return {species, data.moves().at(build.fast_move_id), charged,
        (species.base_attack + build.ivs[0]) * cpm,
        (species.base_defense + build.ivs[1]) * cpm,
        std::max(10, static_cast<int>(std::floor((species.base_stamina + build.ivs[2]) * cpm)))};
}

int damage(const Dataset& data, const Fighter& attacker, const Fighter& defender, const Move& move) {
    const bool same_type = move.type == attacker.species.type1 || move.type == attacker.species.type2;
    const int exponent = data.type_exponent(move.type, defender.species.type1) +
        data.type_exponent(move.type, defender.species.type2);
    const double multiplier = std::pow(1.6, exponent) * (same_type ? 1.2 : 1.0);
    return static_cast<int>(std::floor(0.65 * move.power * multiplier * attacker.attack / defender.defense)) + 1;
}

struct BattleState {
    const Fighter& fighter;
    int hp;
    int shields;
    int energy = 0;
    int remaining = 0;
    const Move* action = nullptr;
};

int advance(const Dataset& data, BattleState& actor, BattleState& target) {
    if (actor.remaining == 0) {
        actor.action = &actor.fighter.fast;
        int best_damage = 0;
        for (const auto* move : actor.fighter.charged) {
            if (!move || move->energy_cost > actor.energy) {
                continue;
            }
            const int hit = damage(data, actor.fighter, target.fighter, *move);
            if (hit > best_damage) {
                actor.action = move;
                best_damage = hit;
            }
        }
        actor.remaining = actor.action->turns;
    }

    if (--actor.remaining != 0) {
        return 0;
    }
    const Move& move = *actor.action;
    actor.energy = std::min(100, actor.energy + move.energy_gain - move.energy_cost);
    if (move.energy_cost > 0 && target.shields > 0) {
        --target.shields;
        return 1;
    }
    return damage(data, actor.fighter, target.fighter, move);
}

Outcome simulate(const Dataset& data, const Fighter& candidate, const Fighter& rival, int shields) {
    BattleState left{candidate, candidate.hp, shields};
    BattleState right{rival, rival.hp, shields};
    for (int turn = 0; turn < 480; ++turn) {
        const int dealt = advance(data, left, right);
        const int received = advance(data, right, left);
        left.hp -= received;
        right.hp -= dealt;
        if (left.hp <= 0 || right.hp <= 0) {
            if (left.hp <= 0 && right.hp <= 0) {
                return Outcome::tie;
            }
            return left.hp > 0 ? Outcome::win : Outcome::loss;
        }
    }
    return Outcome::tie;
}

} // namespace

std::vector<Scenario> small_scenarios(const Dataset& data) {
    const std::array<std::array<int, 3>, 3> lineups{{{0, 4, 14}, {2, 6, 8}, {10, 12, 5}}};
    const std::array<std::array<int, 3>, 3> profiles{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}};
    std::vector<Scenario> scenarios;
    for (auto lineup : lineups) {
        for (int order = 0; order < 2; ++order) {
            Team rival{};
            for (std::size_t pos = 0; pos < rival.size(); ++pos) {
                const auto& build = data.builds().at(lineup[pos]);
                rival[pos] = {build.species_id, build.id, static_cast<Role>(pos)};
            }
            for (const auto& shields : profiles) {
                scenarios.push_back({rival, shields});
            }
            std::swap(lineup.front(), lineup.back());
        }
    }
    return scenarios;
}

std::vector<Scenario> evaluation_scenarios(const Dataset& data) {
    if (data.rival_scenarios().empty()) {
        return small_scenarios(data);
    }
    std::vector<Scenario> scenarios;
    for (const auto& source : data.rival_scenarios()) {
        Team rival{};
        for (std::size_t pos = 0; pos < rival.size(); ++pos) {
            const auto& build = data.builds().at(source.builds[pos]);
            rival[pos] = {build.species_id, build.id, static_cast<Role>(pos)};
        }
        scenarios.push_back({rival, source.shields});
    }
    return scenarios;
}

double Fitness::average() const {
    const int trials = wins + ties + losses;
    if (trials == 0) {
        throw std::logic_error("Sin escenarios evaluados");
    }
    return static_cast<double>(points()) / (2.0 * trials);
}

Evaluator::Evaluator(const Dataset& data, std::vector<Scenario> scenarios)
    : data_(data), scenarios_(std::move(scenarios)) {
    if (scenarios_.empty()) {
        throw std::invalid_argument("Se requiere al menos un escenario");
    }
    for (const auto& scenario : scenarios_) {
        if (!data_.is_valid(scenario.rival) ||
            std::any_of(scenario.shields.begin(), scenario.shields.end(),
                        [](int shields) { return shields < 0 || shields > 2; })) {
            throw std::invalid_argument("Escenario invalido");
        }
    }

    std::vector<Fighter> fighters;
    for (const auto& [id, build] : data_.builds()) {
        index_.emplace(id, fighters.size());
        fighters.push_back(make_fighter(data_, build));
    }
    std::vector<const Fighter*> rivals;
    for (const auto& scenario : scenarios_) {
        for (const auto& gene : scenario.rival) {
            if (rival_index_.emplace(gene.build_id, rivals.size()).second) {
                rivals.push_back(&fighters[index_.at(gene.build_id)]);
            }
        }
    }
    duels_.reserve(fighters.size() * rivals.size());
    for (const auto& candidate : fighters) {
        for (const auto* rival : rivals) {
            duels_.push_back({simulate(data_, candidate, *rival, 0),
                              simulate(data_, candidate, *rival, 1),
                              simulate(data_, candidate, *rival, 2)});
        }
    }
}

Outcome Evaluator::duel(int candidate, int rival, int shields) const {
    if (shields < 0 || shields > 2) {
        throw std::out_of_range("Cantidad de escudos fuera de rango");
    }
    const auto cached = rival_index_.find(rival);
    if (cached != rival_index_.end()) {
        return duels_.at(index_.at(candidate) * rival_index_.size() + cached->second).at(shields);
    }
    return simulate(data_, make_fighter(data_, data_.builds().at(candidate)),
                    make_fighter(data_, data_.builds().at(rival)), shields);
}

Fitness Evaluator::evaluate(const Team& team) const {
    if (!data_.is_valid(team)) {
        throw std::invalid_argument("Equipo invalido antes de evaluar");
    }
    Fitness fitness;
    for (const auto& scenario : scenarios_) {
        int balance = 0;
        for (std::size_t pos = 0; pos < team.size(); ++pos) {
            balance += static_cast<int>(duel(team[pos].build_id, scenario.rival[pos].build_id,
                                             scenario.shields[pos])) - 1;
        }
        if (balance > 0) {
            ++fitness.wins;
        } else if (balance < 0) {
            ++fitness.losses;
        } else {
            ++fitness.ties;
        }
    }
    return fitness;
}

} // namespace pogo
