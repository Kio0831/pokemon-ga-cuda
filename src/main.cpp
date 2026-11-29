#include "evaluator.hpp"

#include <iostream>
#include <stdexcept>
#include <string_view>

int main(int argc, char* argv[]) {
    std::filesystem::path directory = "data/processed";
    bool run_exhaustive = false;
    if (argc > 1 && std::string_view(argv[1]) == "--exhaustive") {
        run_exhaustive = true;
    }
    const int directory_index = run_exhaustive ? 2 : 1;
    if (argc > directory_index + 1) {
        std::cerr << "Uso: pokemon_ga [--exhaustive] [directorio-de-datos]\n";
        return 2;
    }
    if (argc > directory_index) {
        directory = argv[directory_index];
    }
    try {
        const auto data = pogo::Dataset::load(directory);
        std::cout << data.species().size() << " especies, " << data.builds().size()
                  << " builds legales y " << data.moves().size() << " movimientos\n";
        if (run_exhaustive) {
            const pogo::Evaluator evaluator(data, pogo::small_scenarios(data));
            const auto result = pogo::exhaustive(data, evaluator);
            std::cout << "Equipos evaluados: " << result.evaluations
                      << "\nFitness optimo: " << result.fitness.average() << " ("
                      << result.fitness.wins << " victorias, " << result.fitness.ties
                      << " empates, " << result.fitness.losses << " derrotas)\n";
            for (const auto& gene : result.best) {
                std::cout << "Rol " << static_cast<int>(gene.role) << ": especie "
                          << gene.species_id << ", build " << gene.build_id << '\n';
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
