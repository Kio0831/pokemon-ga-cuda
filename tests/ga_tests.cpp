#include "ga.hpp"

#include <iostream>
#include <stdexcept>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    using namespace pogo;
    try {
        check(argc == 2, "Falta el directorio del catalogo");
        const auto data = Dataset::load(argv[1]);
        const Evaluator evaluator(data, small_scenarios(data));

        GaOptions options{60, 42, 20, 3, 1.0, 1.0, 2, 10};
        std::vector<std::size_t> batch_sizes;
        const auto inspect_batch = [&](const std::vector<Team>& batch) {
            batch_sizes.push_back(batch.size());
            std::vector<Fitness> scores;
            for (const auto& team : batch) {
                check(data.is_valid(team), "El genetico envio un equipo ilegal para evaluacion");
                scores.push_back(evaluator.evaluate(team));
            }
            return scores;
        };
        const auto result = run_ga(data, inspect_batch, options);
        const auto replay = run_ga_cpu(data, evaluator, options);
        check(batch_sizes == std::vector<std::size_t>{20, 18, 18, 4}, "Lotes o elitismo incorrectos");
        check(result.best.evaluations == 60 && replay.best.evaluations == 60, "Presupuesto incorrecto");
        check(result.history.size() == 4 && replay.history.size() == 4, "Historial incompleto");
        check(result.history.back().population == 6, "Tamano incorrecto de la generacion parcial");

        double best = -1;
        for (std::size_t i = 0; i < result.history.size(); ++i) {
            const auto& first = result.history[i];
            const auto& second = replay.history[i];
            check(first.generation == i && first.best_fitness >= best, "Historial incoherente");
            check(first.evaluations == second.evaluations && first.best_fitness == second.best_fitness &&
                  first.mean_fitness == second.mean_fitness, "La semilla no reprodujo el historial");
            best = first.best_fitness;
        }
        for (std::size_t i = 0; i < result.best.best.size(); ++i) {
            check(result.best.best[i].build_id == replay.best.best[i].build_id, "La semilla no reprodujo el equipo");
        }
        check(evaluator.evaluate(result.best.best).points() == result.best.fitness.points(), "Fitness incoherente");

        options.generations = 0;
        check(run_ga_cpu(data, evaluator, options).best.evaluations == 20, "No se respeto el limite de generaciones");
        options.budget = 1;
        check(run_ga_cpu(data, evaluator, options).best.evaluations == 1, "Presupuesto menor que la poblacion");
        options.elites = options.population;
        bool rejected = false;
        try {
            run_ga_cpu(data, evaluator, options);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "Se acepto una configuracion sin espacio para descendencia");
        std::cout << "Equipos validos, elitismo, semilla y ambos criterios de paro verificados\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
