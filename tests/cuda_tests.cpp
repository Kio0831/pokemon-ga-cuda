#include "evaluator_cuda.hpp"
#include "ga.hpp"

#include <iostream>
#include <stdexcept>

namespace {

void equal_counts(const pogo::Fitness& expected, const pogo::Fitness& actual) {
    if (expected.wins != actual.wins || expected.ties != actual.ties || expected.losses != actual.losses) {
        throw std::runtime_error("CPU y CUDA devolvieron distintos resultados");
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc != 2) {
            throw std::invalid_argument("Falta el directorio del catalogo");
        }
        std::string reason;
        if (!pogo::CudaEvaluator::available(reason)) {
            std::cout << "CUDA no disponible: " << reason << '\n';
            return 77;
        }
        const auto data = pogo::Dataset::load(argv[1]);
        auto scenarios = pogo::small_scenarios(data);
        const auto original = scenarios;
        for (int repeat = 1; repeat < 8; ++repeat) {
            scenarios.insert(scenarios.end(), original.begin(), original.end());
        }
        const pogo::Evaluator cpu(data, scenarios);
        const pogo::BatchFitnessTable table(data, cpu);
        pogo::CudaEvaluator gpu(table);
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
        const auto scores = gpu.evaluate(teams);
        for (std::size_t i = 0; i < teams.size(); ++i) {
            equal_counts(cpu.evaluate(teams[i]), scores.at(i));
        }

        const pogo::GaOptions options{100, 42, 20, 3, 0.8, 0.05, 2, 5};
        const auto host = pogo::run_ga_cpu(data, cpu, options);
        const auto device = pogo::run_ga(data, [&](const auto& batch) { return gpu.evaluate(batch); }, options);
        equal_counts(host.best.fitness, device.best.fitness);
        if (host.best.evaluations != device.best.evaluations || host.history.size() != device.history.size()) {
            throw std::runtime_error("Cambió el presupuesto o el historial del AG");
        }
        for (std::size_t pos = 0; pos < host.best.best.size(); ++pos) {
            if (host.best.best[pos].build_id != device.best.best[pos].build_id) {
                throw std::runtime_error("Cambió el mejor equipo del AG");
            }
        }
        for (std::size_t i = 0; i < host.history.size(); ++i) {
            if (host.history[i].evaluations != device.history[i].evaluations ||
                host.history[i].mean_fitness != device.history[i].mean_fitness ||
                host.history[i].best_fitness != device.history[i].best_fitness) {
                throw std::runtime_error("Cambió el historial del AG");
            }
        }
        std::cout << teams.size() << " equipos y una corrida del AG coincidieron en CPU y CUDA\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
