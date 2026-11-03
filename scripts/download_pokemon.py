import csv
import time
from pathlib import Path

import requests


NUM_POKEMON = 100
API_URL = "https://pokeapi.co/api/v2/pokemon/"

# Busca la carpeta principal del proyecto.
PROJECT_DIR = Path(__file__).resolve().parent.parent

# Lugar donde se guardará el archivo descargado.
OUTPUT_FILE = PROJECT_DIR / "data" / "pokemon.csv"


def obtener_pokemon(pokemon_id):
    url = f"{API_URL}{pokemon_id}"

    respuesta = requests.get(url, timeout=30)
    respuesta.raise_for_status()

    datos = respuesta.json()

    # Convierte la lista de estadísticas en un diccionario.
    estadisticas = {}

    for elemento in datos["stats"]:
        nombre = elemento["stat"]["name"]
        valor = elemento["base_stat"]
        estadisticas[nombre] = valor

    # Ordena los tipos del Pokémon.
    tipos = sorted(
        datos["types"],
        key=lambda elemento: elemento["slot"]
    )

    tipo_1 = tipos[0]["type"]["name"]

    if len(tipos) > 1:
        tipo_2 = tipos[1]["type"]["name"]
    else:
        tipo_2 = "none"

    return {
        "id": datos["id"],
        "name": datos["name"],
        "hp": estadisticas["hp"],
        "attack": estadisticas["attack"],
        "defense": estadisticas["defense"],
        "special_attack": estadisticas["special-attack"],
        "special_defense": estadisticas["special-defense"],
        "speed": estadisticas["speed"],
        "type_1": tipo_1,
        "type_2": tipo_2
    }


def main():
    pokemon_descargados = []

    # Crea la carpeta data si todavía no existe.
    OUTPUT_FILE.parent.mkdir(parents=True, exist_ok=True)

    for pokemon_id in range(1, NUM_POKEMON + 1):
        try:
            pokemon = obtener_pokemon(pokemon_id)
            pokemon_descargados.append(pokemon)

            print(
                f"{pokemon_id:3}/{NUM_POKEMON}: "
                f"{pokemon['name']} descargado"
            )

            time.sleep(0.05)

        except requests.RequestException as error:
            print(f"Error descargando Pokémon {pokemon_id}: {error}")

    columnas = [
        "id",
        "name",
        "hp",
        "attack",
        "defense",
        "special_attack",
        "special_defense",
        "speed",
        "type_1",
        "type_2"
    ]

    with OUTPUT_FILE.open(
        mode="w",
        newline="",
        encoding="utf-8"
    ) as archivo:
        escritor = csv.DictWriter(
            archivo,
            fieldnames=columnas
        )

        escritor.writeheader()
        escritor.writerows(pokemon_descargados)

    print()
    print(f"Pokémon guardados: {len(pokemon_descargados)}")
    print(f"Archivo creado en: {OUTPUT_FILE}")


if __name__ == "__main__":
    main()