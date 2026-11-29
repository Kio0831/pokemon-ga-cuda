#include "batch_fitness.hpp"

#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    try {
        if (argc != 2) {
            throw std::invalid_argument("Falta el directorio del catalogo");
        }
        const auto data = pogo::Dataset::load(argv[1]);
        const pogo::Evaluator reference(data, pogo::small_scenarios(data));
        const pogo::BatchFitnessTable table(data, reference);
        std::vector<pogo::Team> teams;
        for (const auto& [i, a] : data.builds()) {
            for (const auto& [j, b] : data.builds()) {
                for (const auto& [k, c] : data.builds()) {
                    if (a.species_id != b.species_id && a.species_id != c.species_id &&
                        b.species_id != c.species_id) {
                        teams.push_back({{{a.species_id, i, pogo::Role::lead},
                                          {b.species_id, j, pogo::Role::safe_switch},
                                          {c.species_id, k, pogo::Role::closer}}});
                    }
                }
            }
        }
        const auto packed = table.encode(teams);
        for (std::size_t i = 0; i < teams.size(); ++i) {
            pogo::Fitness actual;
            for (int scenario = 0; scenario < table.scenario_count(); ++scenario) {
                const int balance = pogo::scenario_balance(table.scores().data(), &packed[i * 3],
                                                          scenario, table.scenario_count());
                actual.wins += balance > 0;
                actual.ties += balance == 0;
                actual.losses += balance < 0;
            }
            const auto expected = reference.evaluate(teams[i]);
            if (actual.wins != expected.wins || actual.ties != expected.ties || actual.losses != expected.losses) {
                throw std::runtime_error("La tabla en lotes no coincide con el evaluador CPU");
            }
        }
        if (teams.size() != 2688) {
            throw std::runtime_error("Numero de equipos de prueba incorrecto");
        }
        std::cout << "Tabla de evaluacion en lotes verificada con 2688 equipos\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
