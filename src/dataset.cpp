#include "dataset.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace pogo {
namespace {

template <std::size_t N, typename ReadRow>
void read_csv(const std::filesystem::path& file, std::string_view header, ReadRow read_row) {
    std::ifstream input(file);
    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("No se pudo leer " + file.string());
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (line != header) {
        throw std::runtime_error("Encabezado incorrecto en " + file.string());
    }

    std::size_t line_number = 1;
    while (std::getline(input, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        try {
            std::array<int, N> values{};
            std::string_view fields(line);
            for (std::size_t i = 0; i < values.size(); ++i) {
                const auto comma = fields.find(',');
                const auto field = fields.substr(0, comma);
                if (field.empty() || (comma == std::string_view::npos) != (i + 1 == N)) {
                    throw std::runtime_error("Cantidad de campos incorrecta");
                }
                const auto result = std::from_chars(field.data(), field.data() + field.size(), values[i]);
                if (result.ec != std::errc{} || result.ptr != field.data() + field.size()) {
                    throw std::runtime_error("Se esperaba un entero");
                }
                if (comma != std::string_view::npos) {
                    fields.remove_prefix(comma + 1);
                }
            }
            read_row(values);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(file.string() + ":" + std::to_string(line_number) + ": " + error.what());
        }
    }
    if (input.bad()) {
        throw std::runtime_error("Error de lectura en " + file.string());
    }
}

bool valid_type(int type) {
    return type >= 0 && type < 18;
}

} // namespace

Dataset Dataset::load(const std::filesystem::path& directory) {
    Dataset data;

    read_csv<6>(directory / "species.csv", "species_id,base_atk,base_def,base_stamina,type_1,type_2",
        [&](const auto& row) {
            const auto [id, attack, defense, stamina, type1, type2] = row;
            if (id < 0 || attack <= 0 || defense <= 0 || stamina <= 0 || !valid_type(type1) ||
                (type2 != -1 && (!valid_type(type2) || type1 == type2))) {
                throw std::runtime_error("Especie invalida");
            }
            if (!data.species_.emplace(id, Species{id, attack, defense, stamina, type1, type2}).second) {
                throw std::runtime_error("ID de especie duplicado");
            }
        });

    read_csv<6>(directory / "moves.csv", "move_id,type_id,power,energy_gain,energy_cost,turns",
        [&](const auto& row) {
            const auto [id, type, power, gain, cost, turns] = row;
            const bool fast = gain > 0 && cost == 0;
            const bool charged = gain == 0 && cost > 0;
            if (id < 0 || !valid_type(type) || power < 0 || turns < 1 || (!fast && !charged)) {
                throw std::runtime_error("Movimiento invalido");
            }
            if (!data.moves_.emplace(id, Move{id, type, power, gain, cost, turns}).second) {
                throw std::runtime_error("ID de movimiento duplicado");
            }
        });

    read_csv<2>(directory / "learnsets.csv", "species_id,move_id", [&](const auto& row) {
        const auto [species, move] = row;
        if (!data.species_.count(species) || !data.moves_.count(move)) {
            throw std::runtime_error("Referencia desconocida en el repertorio");
        }
        if (!data.learnsets_[species].insert(move).second) {
            throw std::runtime_error("Movimiento duplicado en el repertorio");
        }
    });

    read_csv<10>(directory / "builds.csv",
        "build_id,species_id,iv_atk,iv_def,iv_stamina,level_x2,cp,fast_move_id,charged_move_1_id,charged_move_2_id",
        [&](const auto& row) {
            const auto [id, species, atk, def, sta, level_x2, cp, fast, charged1, charged2] = row;
            const Build build{id, species, {atk, def, sta}, level_x2, cp, fast, {charged1, charged2}};
            if (!data.is_legal_build(build)) {
                throw std::runtime_error("Build ilegal para Liga Super");
            }
            if (!data.builds_.emplace(id, build).second) {
                throw std::runtime_error("ID de build duplicado");
            }
        });

    read_csv<2>(directory / "level_cpm.csv", "level_x2,cpm_e9", [&](const auto& row) {
        const auto [level, cpm] = row;
        if (level < 2 || level > 100 || cpm <= 0 || cpm >= 1000000000 ||
            !data.level_cpm_e9_.emplace(level, cpm).second) {
            throw std::runtime_error("Multiplicador de nivel invalido o duplicado");
        }
    });
    std::set<std::pair<int, int>> type_pairs;
    read_csv<3>(directory / "type_effectiveness.csv", "attack_type,defense_type,exponent",
        [&](const auto& row) {
            const auto [attack, defense, exponent] = row;
            if (!valid_type(attack) || !valid_type(defense) || exponent < -2 || exponent > 1 ||
                !type_pairs.emplace(attack, defense).second) {
                throw std::runtime_error("Par de tipos invalido o duplicado");
            }
            data.type_effectiveness_[attack][defense] = exponent;
        });
    if (type_pairs.size() != 18 * 18 || data.level_cpm_e9_.size() != 99) {
        throw std::runtime_error("Faltan multiplicadores de tipo o nivel");
    }

    for (const auto& [id, build] : data.builds_) {
        data.builds_by_species_[build.species_id].push_back(id);
    }
    if (data.builds_by_species_.size() < Team{}.size()) {
        throw std::runtime_error("El catalogo requiere tres especies con builds legales");
    }
    const auto scenarios_file = directory / "scenarios.csv";
    if (std::filesystem::exists(scenarios_file)) {
        std::set<std::array<int, 6>> seen;
        read_csv<6>(scenarios_file, "lead_build,switch_build,closer_build,lead_shields,switch_shields,closer_shields",
            [&](const auto& row) {
                const auto [lead, change, closer, s0, s1, s2] = row;
                std::set<int> species;
                for (const int id : {lead, change, closer}) {
                    const auto build = data.builds_.find(id);
                    if (build == data.builds_.end() || !species.insert(build->second.species_id).second) {
                        throw std::runtime_error("Rival con build desconocida o especie repetida");
                    }
                }
                if (s0 < 0 || s0 > 2 || s1 < 0 || s1 > 2 || s2 < 0 || s2 > 2 ||
                    s0 + s1 + s2 > 2 || !seen.insert(row).second) {
                    throw std::runtime_error("Escudos invalidos o escenario repetido");
                }
                data.rival_scenarios_.push_back({{lead, change, closer}, {s0, s1, s2}});
            });
        if (data.rival_scenarios_.empty()) {
            throw std::runtime_error("El archivo de escenarios esta vacio");
        }
    }
    return data;
}

std::uint64_t Dataset::ordered_team_count() const {
    std::uint64_t singles = 0;
    std::uint64_t pairs = 0;
    std::uint64_t triples = 0;
    for (const auto& entry : builds_by_species_) {
        const auto count = static_cast<std::uint64_t>(entry.second.size());
        triples += pairs * count;
        pairs += singles * count;
        singles += count;
    }
    return 6 * triples;
}

bool Dataset::is_legal_build(const Build& build) const {
    if (build.id < 0 || !species_.count(build.species_id) ||
        build.cp < 10 || build.cp > great_league_cp || build.level_x2 < 2 || build.level_x2 > 100 ||
        std::any_of(build.ivs.begin(), build.ivs.end(), [](int iv) { return iv < 0 || iv > 15; })) {
        return false;
    }
    const auto learnset = learnsets_.find(build.species_id);
    if (learnset == learnsets_.end()) {
        return false;
    }

    const auto is_known = [&](int id, bool fast) {
        const auto move = moves_.find(id);
        return move != moves_.end() && learnset->second.count(id) &&
            (fast ? move->second.energy_gain > 0 : move->second.energy_cost > 0);
    };

    if (!is_known(build.fast_move_id, true)) {
        return false;
    }
    const auto [first, second] = build.charged_move_ids;
    if (first == no_move) {
        return second == no_move;
    }
    return is_known(first, false) && (second == no_move || (first != second && is_known(second, false)));
}

bool Dataset::is_valid(const Team& team) const {
    std::set<int> seen;
    for (std::size_t pos = 0; pos < team.size(); ++pos) {
        const auto& gene = team[pos];
        const auto build = builds_.find(gene.build_id);
        if (gene.role != static_cast<Role>(pos) || build == builds_.end() ||
            build->second.species_id != gene.species_id || !seen.insert(gene.species_id).second) {
            return false;
        }
    }
    return true;
}

void Dataset::repair(Team& team) const {
    if (builds_by_species_.size() < team.size()) {
        throw std::logic_error("Se requieren tres especies con builds legales");
    }

    std::set<int> reserved;
    std::array<bool, Team{}.size()> replace{};
    for (std::size_t pos = 0; pos < team.size(); ++pos) {
        const int species = team[pos].species_id;
        replace[pos] = !builds_by_species_.count(species) || !reserved.insert(species).second;
    }

    for (std::size_t pos = 0; pos < team.size(); ++pos) {
        auto& gene = team[pos];
        if (replace[pos]) {
            const auto available = std::find_if(builds_by_species_.begin(), builds_by_species_.end(),
                [&](const auto& entry) { return !reserved.count(entry.first); });
            gene.species_id = available->first;
            reserved.insert(gene.species_id);
        }
        const auto build = builds_.find(gene.build_id);
        if (build == builds_.end() || build->second.species_id != gene.species_id) {
            gene.build_id = builds_by_species_.at(gene.species_id).front();
        }
        gene.role = static_cast<Role>(pos);
    }
}

} // namespace pogo
