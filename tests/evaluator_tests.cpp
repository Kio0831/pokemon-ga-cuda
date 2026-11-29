#include "evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void check(bool passed, const char* message) {
    if (!passed) {
        throw std::runtime_error(message);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    using namespace pogo;
    try {
        check(argc == 2, "Falta el directorio del catalogo");
        const auto data = Dataset::load(argv[1]);
        check(data.type_exponent(0, 13) == -2, "Normal contra Fantasma en GO debe resistirse dos veces");
        const auto scenarios = small_scenarios(data);
        check(scenarios.size() == 18, "Cantidad de escenarios incorrecta");
        const Evaluator evaluator(data, scenarios);

        const auto twin = scenarios.front().rival;
        const Evaluator mirror(data, {scenarios.front()});
        check(mirror.evaluate(twin).average() == 0.5, "Un equipo espejo debe empatar");
        check(std::abs(Fitness{2, 1, 1}.average() - 0.625) < 1e-12, "Formula de fitness incorrecta");

        bool shields_matter = false;
        for (const auto& candidate : data.builds()) {
            for (const auto& rival : data.builds()) {
                const auto no_shields = evaluator.duel(candidate.first, rival.first, 0);
                const auto one_shield = evaluator.duel(candidate.first, rival.first, 1);
                shields_matter |= no_shields != one_shield;
                check(static_cast<int>(no_shields) +
                      static_cast<int>(evaluator.duel(rival.first, candidate.first, 0)) == 2,
                      "Invertir los lados debe invertir el resultado");
            }
        }
        check(shields_matter, "Los escudos deben cambiar algun duelo");

        const auto result = exhaustive(data, evaluator);
        check(result.evaluations == 2688, "La enumeracion debe evaluar cada equipo legal una vez");
        check(data.is_valid(result.best) && result.fitness.wins == 18 &&
              result.fitness.ties == 0 && result.fitness.losses == 0, "Optimo inesperado");

        auto reversed = result.best;
        std::swap(reversed.front(), reversed.back());
        data.repair(reversed);
        check(evaluator.evaluate(reversed).points() != result.fitness.points(), "El orden debe cambiar el fitness");

        auto invalid = result.best;
        invalid.back().build_id = invalid.front().build_id;
        bool rejected = false;
        try {
            evaluator.evaluate(invalid);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "El evaluador debe rechazar equipos ilegales");
        std::cout << "18 escenarios, 2688 equipos y optimo de 18/18 verificados\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
