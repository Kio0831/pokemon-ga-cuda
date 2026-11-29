#pragma once

#include <array>

namespace pogo {

constexpr int no_move = -1;
constexpr int great_league_cp = 1500;

enum class Role : int { lead, safe_switch, closer };

struct Gene {
    int species_id;
    int build_id;
    Role role;
};

using Team = std::array<Gene, 3>;

struct Species {
    int id;
    int base_attack;
    int base_defense;
    int base_stamina;
    int type1;
    int type2;
};

struct Move {
    int id;
    int type;
    int power;
    int energy_gain;
    int energy_cost;
    int turns;
};

struct Build {
    int id;
    int species_id;
    std::array<int, 3> ivs;
    int level_x2;
    int cp;
    int fast_move_id;
    std::array<int, 2> charged_move_ids;
};

} // namespace pogo
