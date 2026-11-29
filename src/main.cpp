#include "baselines.hpp"

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

template <class UInt>
UInt parse_unsigned(std::string_view text) {
    UInt value{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        throw std::invalid_argument("El presupuesto y la semilla deben ser enteros sin signo");
    }
    return value;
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
    const int directory_index = baselines ? 4 : (exhaustive ? 2 : 1);
    if (argc > directory_index + 1 || (baselines && argc < 4) ||
        (!exhaustive && !baselines && option.substr(0, 2) == "--")) {
        std::cerr << "Uso: pokemon_ga [--exhaustive | --baselines PRESUPUESTO SEMILLA] [directorio-de-datos]\n";
        return 2;
    }

    try {
        const auto budget = baselines ? parse_unsigned<std::size_t>(argv[2]) : 0;
        const auto seed = baselines ? parse_unsigned<std::uint32_t>(argv[3]) : 0;
        const auto data = pogo::Dataset::load(argc > directory_index ? argv[directory_index] : "data/processed");
        std::cout << data.species().size() << " especies, " << data.builds().size()
                  << " builds legales y " << data.moves().size() << " movimientos\n";
        if (exhaustive || baselines) {
            const pogo::Evaluator evaluator(data, pogo::small_scenarios(data));
            if (exhaustive) {
                show_result("Enumeracion exhaustiva", pogo::exhaustive(data, evaluator));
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
