import csv
import time
from pathlib import Path

import requests


PROJECT_DIR = Path(__file__).resolve().parent.parent

TYPE_MAPPING_FILE = PROJECT_DIR / "data" / "type_mapping.csv"
OUTPUT_FILE = PROJECT_DIR / "data" / "type_effectiveness.csv"

API_URL = "https://pokeapi.co/api/v2/type/"


def leer_tipos():
    """
    Lee los 18 tipos y sus identificadores desde type_mapping.csv.
    """

    types = []

    with TYPE_MAPPING_FILE.open(
        mode="r",
        newline="",
        encoding="utf-8"
    ) as file:
        reader = csv.DictReader(file)

        for row in reader:
            types.append({
                "id": int(row["type_id"]),
                "name": row["type_name"]
            })

    # Garantiza que queden ordenados del 0 al 17.
    types.sort(key=lambda pokemon_type: pokemon_type["id"])

    return types


def descargar_relaciones(type_name):
    """
    Descarga las relaciones de daño de un tipo desde PokéAPI.
    """

    url = f"{API_URL}{type_name}"

    response = requests.get(url, timeout=30)
    response.raise_for_status()

    return response.json()["damage_relations"]


def crear_matriz(types):
    """
    La fila representa el tipo atacante.
    La columna representa el tipo defensor.
    """

    number_of_types = len(types)

    # Por defecto, todos los ataques tienen efectividad normal: 1.0.
    matrix = [
        [1.0 for _ in range(number_of_types)]
        for _ in range(number_of_types)
    ]

    type_to_id = {
        pokemon_type["name"]: pokemon_type["id"]
        for pokemon_type in types
    }

    for attacking_type in types:
        attacker_id = attacking_type["id"]
        attacker_name = attacking_type["name"]

        damage_relations = descargar_relaciones(attacker_name)

        # Ataques super efectivos.
        for defender in damage_relations["double_damage_to"]:
            defender_name = defender["name"]

            if defender_name in type_to_id:
                defender_id = type_to_id[defender_name]
                matrix[attacker_id][defender_id] = 2.0

        # Ataques poco efectivos.
        for defender in damage_relations["half_damage_to"]:
            defender_name = defender["name"]

            if defender_name in type_to_id:
                defender_id = type_to_id[defender_name]
                matrix[attacker_id][defender_id] = 0.5

        # Ataques que no producen daño.
        for defender in damage_relations["no_damage_to"]:
            defender_name = defender["name"]

            if defender_name in type_to_id:
                defender_id = type_to_id[defender_name]
                matrix[attacker_id][defender_id] = 0.0

        print(f"Relaciones descargadas: {attacker_name}")

        time.sleep(0.05)

    return matrix


def guardar_matriz(types, matrix):
    """
    Guarda una tabla legible donde cada fila es un tipo atacante.
    """

    type_names = [
        pokemon_type["name"]
        for pokemon_type in types
    ]

    columns = [
        "attacking_type_id",
        "attacking_type"
    ] + [
        f"def_{type_name}"
        for type_name in type_names
    ]

    with OUTPUT_FILE.open(
        mode="w",
        newline="",
        encoding="utf-8"
    ) as file:
        writer = csv.writer(file)

        writer.writerow(columns)

        for attacking_type in types:
            type_id = attacking_type["id"]
            type_name = attacking_type["name"]

            writer.writerow(
                [type_id, type_name] + matrix[type_id]
            )


def main():
    if not TYPE_MAPPING_FILE.exists():
        raise FileNotFoundError(
            "No se encontró data/type_mapping.csv. "
            "Ejecuta primero scripts/preprocess.py."
        )

    types = leer_tipos()

    if len(types) != 18:
        raise ValueError(
            f"Se esperaban 18 tipos, pero se encontraron {len(types)}."
        )

    matrix = crear_matriz(types)
    guardar_matriz(types, matrix)

    print()
    print("Matriz creada correctamente.")
    print(f"Dimensiones: {len(matrix)} x {len(matrix[0])}")
    print(f"Archivo: {OUTPUT_FILE}")


if __name__ == "__main__":
    main()