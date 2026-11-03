import csv
from pathlib import Path


# Localiza la carpeta principal del proyecto.
PROJECT_DIR = Path(__file__).resolve().parent.parent

INPUT_FILE = PROJECT_DIR / "data" / "pokemon.csv"
OUTPUT_FILE = PROJECT_DIR / "data" / "pokemon_numeric.csv"
TYPE_MAPPING_FILE = PROJECT_DIR / "data" / "type_mapping.csv"


# Cada tipo tendrá siempre el mismo número.
POKEMON_TYPES = [
    "normal",
    "fire",
    "water",
    "electric",
    "grass",
    "ice",
    "fighting",
    "poison",
    "ground",
    "flying",
    "psychic",
    "bug",
    "rock",
    "ghost",
    "dragon",
    "dark",
    "steel",
    "fairy"
]


# Crea un diccionario como:
# {"normal": 0, "fire": 1, "water": 2, ...}
TYPE_TO_ID = {
    type_name: type_id
    for type_id, type_name in enumerate(POKEMON_TYPES)
}


def convertir_tipo(type_name):
    """
    Convierte el nombre de un tipo a su número.

    El valor -1 representa que el Pokémon no tiene segundo tipo.
    """

    type_name = type_name.strip().lower()

    if type_name == "none":
        return -1

    if type_name not in TYPE_TO_ID:
        raise ValueError(f"Tipo desconocido: {type_name}")

    return TYPE_TO_ID[type_name]


def guardar_mapeo_de_tipos():
    """
    Guarda un archivo que permite consultar qué número representa
    a cada tipo.
    """

    with TYPE_MAPPING_FILE.open(
        mode="w",
        newline="",
        encoding="utf-8"
    ) as file:
        writer = csv.writer(file)

        writer.writerow(["type_id", "type_name"])

        for type_id, type_name in enumerate(POKEMON_TYPES):
            writer.writerow([type_id, type_name])


def preprocesar_pokemon():
    if not INPUT_FILE.exists():
        raise FileNotFoundError(
            f"No se encontró el archivo de entrada: {INPUT_FILE}"
        )

    numeric_rows = []

    with INPUT_FILE.open(
        mode="r",
        newline="",
        encoding="utf-8"
    ) as file:
        reader = csv.DictReader(file)

        for local_index, pokemon in enumerate(reader):
            numeric_rows.append({
                "local_index": local_index,
                "pokemon_id": int(pokemon["id"]),
                "hp": int(pokemon["hp"]),
                "attack": int(pokemon["attack"]),
                "defense": int(pokemon["defense"]),
                "special_attack": int(pokemon["special_attack"]),
                "special_defense": int(pokemon["special_defense"]),
                "speed": int(pokemon["speed"]),
                "type_1": convertir_tipo(pokemon["type_1"]),
                "type_2": convertir_tipo(pokemon["type_2"])
            })

    columns = [
        "local_index",
        "pokemon_id",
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
    ) as file:
        writer = csv.DictWriter(
            file,
            fieldnames=columns
        )

        writer.writeheader()
        writer.writerows(numeric_rows)

    return len(numeric_rows)


def main():
    guardar_mapeo_de_tipos()
    pokemon_count = preprocesar_pokemon()

    print(f"Pokémon procesados: {pokemon_count}")
    print(f"Datos numéricos: {OUTPUT_FILE}")
    print(f"Mapeo de tipos: {TYPE_MAPPING_FILE}")


if __name__ == "__main__":
    main()