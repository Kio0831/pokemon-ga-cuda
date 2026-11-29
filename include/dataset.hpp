#pragma once

#include "types.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <vector>

namespace pogo {

class Dataset {
public:
    static Dataset load(const std::filesystem::path& directory);

    const std::map<int, Species>& species() const { return species_; }
    const std::map<int, Move>& moves() const { return moves_; }
    const std::map<int, Build>& builds() const { return builds_; }
    double level_cpm(int level_x2) const { return level_cpm_e9_.at(level_x2) / 1e9; }
    int type_exponent(int attacker, int defender) const {
        return defender == -1 ? 0 : type_effectiveness_.at(attacker).at(defender);
    }
    bool is_legal_build(const Build& build) const;

    bool is_valid(const Team& team) const;
    void repair(Team& team) const;

private:
    std::map<int, int> level_cpm_e9_;
    std::array<std::array<int, 18>, 18> type_effectiveness_{};
    std::map<int, Species> species_;
    std::map<int, Move> moves_;
    std::map<int, Build> builds_;
    std::map<int, std::set<int>> learnsets_;
    std::map<int, std::vector<int>> builds_by_species_;
};

} // namespace pogo
