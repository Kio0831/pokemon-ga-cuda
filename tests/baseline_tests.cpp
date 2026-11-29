#include "baselines.hpp"

#include <iostream>
#include <stdexcept>

namespace {

void check(bool passed, const char* message) {
    if (!passed) {
        throw std::runtime_error(message);
    }
}

bool same_team(const pogo::Team& left, const pogo::Team& right) {
    for (std::size_t pos = 0; pos < left.size(); ++pos) {
        if (left[pos].species_id != right[pos].species_id ||
            left[pos].build_id != right[pos].build_id || left[pos].role != right[pos].role) {
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    using namespace pogo;
    try {
        check(argc == 2, "Falta el directorio del catalogo");
        const auto data = Dataset::load(argv[1]);
        const Evaluator evaluator(data, small_scenarios(data));
        const auto optimum = exhaustive(data, evaluator).fitness.points();

        const auto first = run_baseline(data, evaluator, Baseline::random, 1, 42);
        for (const auto method : {Baseline::random, Baseline::greedy, Baseline::greedy_local}) {
            int previous = -1;
            for (const std::size_t budget : {1u, 10u, 40u, 100u, 2690u}) {
                const auto result = run_baseline(data, evaluator, method, budget, 42);
                const auto replay = run_baseline(data, evaluator, method, budget, 42);
                check(result.evaluations == budget && replay.evaluations == budget, "Presupuesto incorrecto");
                check(data.is_valid(result.best), "El metodo produjo un equipo invalido");
                check(result.fitness.points() == evaluator.evaluate(result.best).points(), "Fitness inconsistente");
                check(result.fitness.points() == replay.fitness.points() && same_team(result.best, replay.best),
                    "La semilla debe reproducir equipo y fitness");
                check(result.fitness.points() <= optimum && result.fitness.points() >= previous,
                    "Fitness fuera del optimo o decreciente con mayor presupuesto");
                if (budget == 1) {
                    check(same_team(result.best, first.best), "Los metodos deben compartir el primer equipo");
                }
                previous = result.fitness.points();
            }
        }
        bool rejected = false;
        try {
            run_baseline(data, evaluator, Baseline::random, 0, 42);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "Debe rechazarse un presupuesto de cero");
        std::cout << "Tres metodos verificados con cinco presupuestos y repeticion por semilla\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
