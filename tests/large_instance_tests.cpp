#include "batch_fitness.hpp"

#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    try {
        if (argc != 2) {
            throw std::invalid_argument("Falta el directorio del catalogo grande");
        }
        const auto data = pogo::Dataset::load(argv[1]);
        const auto scenarios = pogo::evaluation_scenarios(data);
        if (data.species().size() != 400 || data.builds().size() != 3200 ||
            data.ordered_team_count() != 32522649600ULL || scenarios.size() != 48) {
            throw std::runtime_error("La instancia grande no coincide con la escala prevista");
        }

        const pogo::Evaluator evaluator(data, scenarios);
        const pogo::BatchFitnessTable packed(data, evaluator);
        const auto team = scenarios.front().rival;
        const auto expected = evaluator.evaluate(team);
        const auto keys = packed.encode({team});
        int wins = 0, ties = 0;
        for (int scenario = 0; scenario < packed.scenario_count(); ++scenario) {
            const int balance = pogo::scenario_balance(packed.scores().data(), keys.data(),
                                                      scenario, packed.scenario_count());
            wins += balance > 0;
            ties += balance == 0;
        }
        if (wins != expected.wins || ties != expected.ties || wins + ties + expected.losses != 48) {
            throw std::runtime_error("Discrepancia entre el evaluador CPU y la tabla destinada a CUDA");
        }
        std::cout << "400 especies, 3200 builds, 48 escenarios y 32522649600 equipos verificados\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
