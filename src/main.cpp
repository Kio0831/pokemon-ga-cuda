#include "baselines.hpp"
#include "ga.hpp"
#ifdef POKEMON_ENABLE_CUDA
#include "evaluator_cuda.hpp"
#endif

#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

template <class Number>
Number parse_number(std::string_view text) {
    Number value{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        throw std::invalid_argument("Valor numerico invalido: " + std::string(text));
    }
    return value;
}

void parse_ga_options(int argc, char* argv[], int first, pogo::GaOptions& options) {
    for (int i = first; i < argc; i += 2) {
        const std::string_view key = argv[i];
        if (i + 1 >= argc) {
            throw std::invalid_argument("Falta el valor de " + std::string(key));
        }
        const std::string_view value = argv[i + 1];
        if (key == "--population") {
            options.population = parse_number<std::size_t>(value);
        } else if (key == "--tournament") {
            options.tournament = parse_number<std::size_t>(value);
        } else if (key == "--crossover") {
            options.crossover = parse_number<double>(value);
        } else if (key == "--mutation") {
            options.mutation = parse_number<double>(value);
        } else if (key == "--elites") {
            options.elites = parse_number<std::size_t>(value);
        } else if (key == "--generations") {
            options.generations = parse_number<std::size_t>(value);
        } else {
            throw std::invalid_argument("Opcion desconocida: " + std::string(key));
        }
    }
}

void show_result(std::string_view label, const pogo::SearchResult& result) {
    std::cout << label << '\n'
              << "Equipos evaluados: " << result.evaluations
              << "\nFitness: " << result.fitness.average() << " ("
              << result.fitness.wins << " victorias, " << result.fitness.ties
              << " empates, " << result.fitness.losses << " derrotas)\n";
    for (const auto& gene : result.best) {
        std::cout << "Rol " << static_cast<int>(gene.role) << ": especie "
                  << gene.species_id << ", build " << gene.build_id << '\n';
    }
}

void show_baseline(std::string_view label, const pogo::Dataset& data, const pogo::Evaluator& evaluator,
                   pogo::Baseline method, std::size_t budget, std::uint32_t seed) {
    const auto start = std::chrono::steady_clock::now();
    const auto result = pogo::run_baseline(data, evaluator, method, budget, seed);
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    show_result(label, result);
    std::cout << "Tiempo total (ms): " << elapsed << '\n';
}

void show_ga(bool use_cuda, const pogo::Dataset& data, const pogo::Evaluator& evaluator,
             const pogo::GaOptions& options) {
    const auto start = std::chrono::steady_clock::now();
    pogo::GaResult result;
#ifdef POKEMON_ENABLE_CUDA
    pogo::CudaTiming timing;
    if (use_cuda) {
        std::string reason;
        if (!pogo::CudaEvaluator::available(reason)) {
            throw std::runtime_error("CUDA no disponible: " + reason);
        }
        const pogo::BatchFitnessTable table(data, evaluator);
        pogo::CudaEvaluator cuda(table);
        result = pogo::run_ga(data, [&](const auto& batch) { return cuda.evaluate(batch); }, options);
        timing = cuda.timing();
    } else {
        result = pogo::run_ga_cpu(data, evaluator, options);
    }
#else
    if (use_cuda) {
        throw std::runtime_error("Esta compilacion no incluye CUDA. Configura POKEMON_ENABLE_CUDA=ON.");
    }
    result = pogo::run_ga_cpu(data, evaluator, options);
#endif
    const auto total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    show_result(use_cuda ? "Algoritmo genetico CUDA" : "Algoritmo genetico CPU", result.best);
    std::cout << "Tiempo total del AG (ms): " << total << '\n';
#ifdef POKEMON_ENABLE_CUDA
    if (use_cuda) {
        std::cout << "H2D tabla (ms): " << timing.static_h2d_ms
                  << "\nH2D poblaciones (ms): " << timing.population_h2d_ms
                  << "\nKernels (ms): " << timing.kernel_ms
                  << "\nD2H resultados (ms): " << timing.results_d2h_ms
                  << "\nEvaluacion en lotes (ms): " << timing.batch_total_ms
                  << "\nLotes: " << timing.batches << '\n';
    }
#endif
    std::cout << "generacion,poblacion,evaluaciones,mejor_fitness_acumulado,fitness_medio,tiempo_ms\n";
    for (const auto& row : result.history) {
        std::cout << row.generation << ',' << row.population << ',' << row.evaluations
                  << ',' << row.best_fitness << ',' << row.mean_fitness << ',' << row.elapsed_ms << '\n';
    }
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string_view option = argc > 1 ? argv[1] : "";
    const bool exhaustive = option == "--exhaustive";
    const bool baselines = option == "--baselines";
    const bool use_cuda = option == "--ga-cuda";
    const bool ga = option == "--ga" || use_cuda;
    const bool takes_budget = baselines || ga;
    const int directory_index = takes_budget ? 4 : (exhaustive ? 2 : 1);
    if ((!ga && argc > directory_index + 1) || (takes_budget && argc < 4) ||
        (!exhaustive && !takes_budget && option.substr(0, 2) == "--")) {
        std::cerr << "Uso: pokemon_ga [--exhaustive | --baselines PRESUPUESTO SEMILLA | "
                     "(--ga | --ga-cuda) PRESUPUESTO SEMILLA] [directorio-de-datos] [opciones-AG]\n";
        return 2;
    }

    try {
        const auto budget = takes_budget ? parse_number<std::size_t>(argv[2]) : 0;
        const auto seed = takes_budget ? parse_number<std::uint32_t>(argv[3]) : 0;
        int first_flag = directory_index;
        std::filesystem::path directory = "data/processed";
        if (argc > directory_index && (!ga || std::string_view(argv[directory_index]).substr(0, 2) != "--")) {
            directory = argv[directory_index];
            ++first_flag;
        }
        pogo::GaOptions ga_options{budget, seed};
        if (ga) {
            parse_ga_options(argc, argv, first_flag, ga_options);
        }
        const auto data = pogo::Dataset::load(directory);
        std::cout << data.species().size() << " especies, " << data.builds().size()
                  << " builds legales y " << data.moves().size() << " movimientos\n";
        std::cout << "Equipos legales ordenados: " << data.ordered_team_count() << '\n';
        if (exhaustive || takes_budget) {
            const pogo::Evaluator evaluator(data, pogo::evaluation_scenarios(data));
            std::cout << "Escenarios por equipo: " << evaluator.scenarios().size() << '\n';
            if (exhaustive) {
                show_result("Enumeracion exhaustiva", pogo::exhaustive(data, evaluator));
            } else if (ga) {
                std::cout << "Semilla: " << seed << ", presupuesto: " << budget << '\n';
                show_ga(use_cuda, data, evaluator, ga_options);
            } else {
                std::cout << "Semilla: " << seed << ", presupuesto por metodo: " << budget << '\n';
                show_baseline("Busqueda aleatoria", data, evaluator, pogo::Baseline::random, budget, seed);
                show_baseline("Voraz", data, evaluator, pogo::Baseline::greedy, budget, seed);
                show_baseline("Voraz + busqueda local 1-swap", data, evaluator, pogo::Baseline::greedy_local, budget, seed);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
