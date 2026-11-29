#include "dataset.hpp"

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

        const auto& builds = data.builds();
        check(data.species().size() == 8 && builds.size() == 16, "Tamano incorrecto del catalogo");
        std::map<int, int> builds_per_species;
        for (const auto& [id, build] : builds) {
            check(build.id == id && data.is_legal_build(build), "Build ilegal");
            ++builds_per_species[build.species_id];
        }
        for (const auto& [species, count] : builds_per_species) {
            check(count == 2, "Cada especie requiere dos builds");
        }

        auto invalid_build = builds.at(0);
        invalid_build.cp = 1501;
        check(!data.is_legal_build(invalid_build), "Acepto PC superiores a 1500");
        invalid_build = builds.at(0);
        invalid_build.charged_move_ids[0] = builds.at(4).charged_move_ids[1];
        check(!data.is_legal_build(invalid_build), "Acepto un movimiento ajeno");
        invalid_build = builds.at(0);
        invalid_build.fast_move_id = invalid_build.charged_move_ids[0];
        check(!data.is_legal_build(invalid_build), "Acepto un cargado como rapido");

        Team valid{{{171, 0, Role::lead}, {184, 2, Role::safe_switch}, {227, 4, Role::closer}}};
        check(data.is_valid(valid), "Rechazo un equipo valido");
        auto invalid = valid;
        invalid[1] = invalid[0];
        check(!data.is_valid(invalid), "Acepto una especie duplicada");
        data.repair(invalid);
        check(data.is_valid(invalid), "Reparacion invalida");
        check(invalid[0].build_id == 0 && invalid[2].build_id == 4,
            "La reparacion debe conservar genes validos distintos");

        invalid = valid;
        invalid[1].build_id = 0;
        check(!data.is_valid(invalid), "Acepto una build de otra especie");
        data.repair(invalid);
        check(data.is_valid(invalid) && invalid[1].species_id == 184, "Reparacion cambio la especie valida");

        invalid = valid;
        invalid[0].role = Role::closer;
        check(!data.is_valid(invalid), "Acepto un rol fuera de su posicion");
        data.repair(invalid);
        check(data.is_valid(invalid), "La reparacion debe restaurar los roles");

        for (const auto& [first, a] : builds) {
            for (const auto& [second, b] : builds) {
                for (const auto& [third, c] : builds) {
                    Team mixed{{{a.species_id, second, Role::closer},
                                {b.species_id, third, Role::lead},
                                {c.species_id, first, Role::lead}}};
                    data.repair(mixed);
                    check(data.is_valid(mixed), "Reparacion invalida para la combinacion de genes");
                }
            }
        }

        Team unknown{{{-1, -1, Role::lead}, {-1, -1, Role::lead}, {-1, -1, Role::lead}}};
        data.repair(unknown);
        check(data.is_valid(unknown), "La reparacion debe sustituir IDs desconocidos");
        std::cout << "Validacion y reparacion verificadas en 4096 combinaciones de genes\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
