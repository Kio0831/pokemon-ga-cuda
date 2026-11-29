#include "baselines.hpp"
#include "ga.hpp"

#include <charconv>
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

} // namespace

int main(int argc, char* argv[]) {
    const std::string_view option = argc > 1 ? argv[1] : "";
    const bool exhaustive = option == "--exhaustive";
    const bool baselines = option == "--baselines";
    const bool ga = option == "--ga";
    const bool takes_budget = baselines || ga;
    const int directory_index = takes_budget ? 4 : (exhaustive ? 2 : 1);
    if ((!ga && argc > directory_index + 1) || (takes_budget && argc < 4) ||
        (!exhaustive && !takes_budget && option.substr(0, 2) == "--")) {
        std::cerr << "Uso: pokemon_ga [--exhaustive | --baselines PRESUPUESTO SEMILLA | "
                     "--ga PRESUPUESTO SEMILLA] [directorio-de-datos] [opciones-AG]\n";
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
        if (exhaustive || takes_budget) {
            const pogo::Evaluator evaluator(data, pogo::small_scenarios(data));
            if (exhaustive) {
                show_result("Enumeracion exhaustiva", pogo::exhaustive(data, evaluator));
            } else if (ga) {
                std::cout << "Semilla: " << seed << ", presupuesto: " << budget << '\n';
                const auto result = pogo::run_ga_cpu(data, evaluator, ga_options);
                show_result("Algoritmo genetico CPU", result.best);
                std::cout << "generacion,poblacion,evaluaciones,mejor_fitness_acumulado,fitness_medio\n";
                for (const auto& row : result.history) {
                    std::cout << row.generation << ',' << row.population << ',' << row.evaluations
                              << ',' << row.best_fitness << ',' << row.mean_fitness << '\n';
                }
            } else {
                std::cout << "Semilla: " << seed << ", presupuesto por metodo: " << budget << '\n';
                show_result("Busqueda aleatoria",
                    pogo::run_baseline(data, evaluator, pogo::Baseline::random, budget, seed));
                show_result("Voraz",
                    pogo::run_baseline(data, evaluator, pogo::Baseline::greedy, budget, seed));
                show_result("Voraz + busqueda local 1-swap",
                    pogo::run_baseline(data, evaluator, pogo::Baseline::greedy_local, budget, seed));
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
