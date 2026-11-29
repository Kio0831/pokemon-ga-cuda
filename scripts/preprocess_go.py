"""Generate the Great League catalogs from the local PvPoke snapshot."""

import argparse
import csv
import hashlib
import json
import math
import re
from pathlib import Path

from preprocess import TYPE_TO_ID

ROOT = Path(__file__).resolve().parents[1]
RAW = ROOT / "data" / "raw" / "pvpoke"
CP_LIMIT = 1500
MAX_LEVEL_X2 = 100

# The first build uses PvPoke's Great League reference IVs and level.
# The second uses perfect IVs and the highest eligible half-level.
PILOT = {
    "lanturn": [("SPARK", "SURF", "THUNDERBOLT"), ("WATER_GUN", "SURF")],
    "azumarill": [("BUBBLE", "ICE_BEAM", "PLAY_ROUGH"), ("BUBBLE", "HYDRO_PUMP")],
    "skarmory": [("AIR_SLASH", "SKY_ATTACK", "BRAVE_BIRD"), ("STEEL_WING", "DRILL_RUN")],
    "umbreon": [("SNARL", "FOUL_PLAY", "DARK_PULSE"), ("FEINT_ATTACK", "FOUL_PLAY")],
    "medicham": [("COUNTER", "ICE_PUNCH", "PSYCHIC"), ("PSYCHO_CUT", "DYNAMIC_PUNCH")],
    "altaria": [("DRAGON_BREATH", "SKY_ATTACK", "DRAGON_PULSE"), ("PECK", "SKY_ATTACK")],
    "whiscash": [("MUD_SHOT", "MUD_BOMB", "BLIZZARD"), ("WATER_GUN", "SCALD")],
    "trevenant": [("SHADOW_CLAW", "SEED_BOMB", "SHADOW_BALL"), ("SUCKER_PUNCH", "FOUL_PLAY")],
}


LARGE_SPECIES = 400
LARGE_LINEUPS = (
    ("lanturn", "skarmory", "trevenant"),
    ("azumarill", "umbreon", "medicham"),
    ("altaria", "whiscash", "lickitung"),
    ("pelipper", "diggersby", "clodsire"),
    ("noctowl", "bastiodon", "sableye"),
    ("toxapex", "mandibuzz", "vigoroth"),
    ("froslass", "gligar", "steelix"),
    ("poliwrath", "stunfisk", "jumpluff"),
)
LARGE_IVS = (
    (10, 15, 15), (11, 15, 15), (12, 15, 15), (13, 15, 15),
    (14, 15, 15), (15, 15, 15), (15, 10, 15), (15, 15, 10),
)
EXCLUDED_TAGS = {"legendary", "mythical", "ultrabeast", "untradeable", "shadow", "mega"}


def base_stats(species):
    return tuple(species["baseStats"][field] for field in ("atk", "def", "hp"))


def regular_moves(species, category):
    restricted = set(species.get("eliteMoves", ())) | set(species.get("legacyMoves", ()))
    return tuple(move for move in dict.fromkeys(species[category]) if move not in restricted)


def highest_eligible_level(stats, ivs, cpms, minimum=2):
    for level_x2 in range(MAX_LEVEL_X2, minimum - 1, -1):
        if combat_power(stats, ivs, cpms[level_x2 - 2]) <= CP_LIMIT:
            return level_x2
    return None


def small_catalog(species_by_key, cpms):
    catalog = {}
    for key, loadouts in PILOT.items():
        species = species_by_key[key]
        level, *reference_ivs = species["defaultIVs"]["cp1500"]
        perfect_ivs = (15, 15, 15)
        perfect_level = highest_eligible_level(base_stats(species), perfect_ivs, cpms)
        builds = ((reference_ivs, int(level * 2)), (perfect_ivs, perfect_level))
        catalog[key] = [(ivs, level, attacks) for (ivs, level), attacks in zip(builds, loadouts, strict=True)]
    return catalog


def large_catalog(species_by_key, cpms):
    preferred = tuple(key for lineup in LARGE_LINEUPS for key in lineup)
    ordered = sorted(species_by_key, key=lambda key: (species_by_key[key]["dex"], key))
    catalog, used_dex = {}, set()
    for key in dict.fromkeys((*preferred, *ordered)):
        species = species_by_key[key]
        dex = species["dex"]
        if (not key.isalnum() or dex in used_dex or not species.get("released") or
                "cp1500" not in species.get("defaultIVs", {}) or
                EXCLUDED_TAGS.intersection(species.get("tags", ()))):
            continue
        fast = regular_moves(species, "fastMoves")
        charged = regular_moves(species, "chargedMoves")
        if not fast or not charged:
            continue
        stats = base_stats(species)
        if combat_power(stats, (15, 15, 15), cpms[38]) > CP_LIMIT:
            continue

        catalog[key] = []
        for index, ivs in enumerate(LARGE_IVS):
            level = highest_eligible_level(stats, ivs, cpms, minimum=40)
            first_charged = (index // len(fast)) % len(charged)
            equipped = [fast[index % len(fast)], charged[first_charged]]
            if len(charged) > 1:
                equipped.append(charged[(first_charged + 1) % len(charged)])
            if index == 0 and key in PILOT:
                equipped = PILOT[key][0]
            catalog[key].append((ivs, level, equipped))
        used_dex.add(dex)
        if len(catalog) == LARGE_SPECIES:
            break

    if len(catalog) != LARGE_SPECIES or not set(preferred).issubset(catalog):
        raise ValueError("El catálogo no permite fijar las 400 especies y sus rivales")
    return catalog


def rival_scenarios(first_build):
    for lineup in LARGE_LINEUPS:
        lead, switch, closer = (first_build[name] for name in lineup)
        for order in ((lead, switch, closer), (closer, switch, lead)):
            for shields in ((0, 0, 0), (1, 0, 0), (1, 1, 0)):
                yield (*order, *shields)


def read_snapshot():
    manifest = json.loads((RAW / "snapshot.json").read_text(encoding="utf-8"))
    paths = ("pokemon.json", "moves.json", "Pokemon.js", "LICENSE", "DamageCalculator.js")
    content = {name: (RAW / name).read_bytes() for name in paths}
    for name, data in content.items():
        if hashlib.sha256(data).hexdigest() != manifest["files"][name]["sha256"]:
            raise ValueError(f"La huella de {name} difiere de la instantánea registrada")

    source = content["Pokemon.js"].decode("utf-8")
    match = re.search(r"\bvar cpms = (\[[\d.,\s]+\]);", source)
    if match is None:
        raise ValueError("No se encontró la tabla de multiplicadores por nivel de PvPoke")
    cpms = json.loads(match[1])
    return (
        json.loads(content["pokemon.json"]), json.loads(content["moves.json"]), cpms,
        content["DamageCalculator.js"].decode("utf-8"),
    )


def type_effectiveness(source):
    ids = TYPE_TO_ID
    matrix = [[0] * len(ids) for _ in ids]
    cases = dict(re.findall(r'case "(\w+)":\s*traits = \{(.*?)\};', source, re.S))
    for defender, defender_id in ids.items():
        for field, exponent in (("weaknesses", 1), ("resistances", -1), ("immunities", -2)):
            values = re.search(rf"{field}:\s*(\[[^\]]*\])", cases[defender])
            for attacker in json.loads(values[1]):
                matrix[ids[attacker]][defender_id] = exponent
    return (
        (attacker, defender, exponent)
        for attacker, row in enumerate(matrix)
        for defender, exponent in enumerate(row)
    )


def combat_power(base_stats, ivs, cpm):
    attack, defense, stamina = (base + iv for base, iv in zip(base_stats, ivs, strict=True))
    return max(10, math.floor(attack * math.sqrt(defense) * math.sqrt(stamina) * cpm**2 / 10))


def validate_build(species, ivs, level_x2, cp, attacks):
    if len(ivs) != 3 or any(type(iv) is not int or not 0 <= iv <= 15 for iv in ivs):
        raise ValueError("Los tres IV deben ser enteros de 0 a 15")
    if type(level_x2) is not int or not 2 <= level_x2 <= MAX_LEVEL_X2:
        raise ValueError("El nivel debe estar entre 1 y 50, en pasos de medio nivel")
    if not 10 <= cp <= CP_LIMIT:
        raise ValueError(f"PC fuera de Liga Super: {cp}")

    fast, *charged = attacks
    if fast not in regular_moves(species, "fastMoves"):
        raise ValueError(f"Ataque rápido ilegal para {species['speciesId']}: {fast}")
    if len(charged) > 2 or len(set(charged)) != len(charged):
        raise ValueError("Se admiten hasta dos ataques cargados distintos")
    for move in charged:
        if move not in regular_moves(species, "chargedMoves"):
            raise ValueError(f"Ataque cargado ilegal para {species['speciesId']}: {move}")


def write_table(directory, filename, header, rows):
    with (directory / filename).open("w", encoding="utf-8", newline="") as file:
        writer = csv.writer(file, lineterminator="\n")
        writer.writerow(header.split(","))
        writer.writerows(rows)


def preprocess(output, instance="small"):
    pokemon, moves, cpms, damage_source = read_snapshot()
    species_by_key = {row["speciesId"]: row for row in pokemon}
    moves_by_key = {row["moveId"]: row for row in moves}
    move_ids = {key: index for index, key in enumerate(sorted(moves_by_key))}
    species_rows, learnsets, builds = [], [], []
    used_moves = set()

    catalog = large_catalog(species_by_key, cpms) if instance == "large" else small_catalog(species_by_key, cpms)
    first_build = {}
    for key, configurations in catalog.items():
        species = species_by_key[key]
        if not species["released"]:
            raise ValueError(f"La especie {key} aún no está disponible en GO")
        dex = species["dex"]
        stats = base_stats(species)
        types = [TYPE_TO_ID[name] for name in species["types"] if name != "none"]
        species_rows.append((dex, *stats, types[0], types[1] if len(types) == 2 else -1))
        for move in regular_moves(species, "fastMoves") + regular_moves(species, "chargedMoves"):
            learnsets.append((dex, move_ids[move]))
            used_moves.add(move)

        first_build[key] = len(builds)
        for ivs, level_x2, attacks in configurations:
            cp = combat_power(stats, ivs, cpms[level_x2 - 2])
            validate_build(species, ivs, level_x2, cp, attacks)
            equipped = [move_ids[move] for move in attacks]
            equipped.extend([-1] * (3 - len(equipped)))
            builds.append((len(builds), dex, *ivs, level_x2, cp, *equipped))

    move_rows = []
    for key in sorted(used_moves):
        move = moves_by_key[key]
        move_rows.append((
            move_ids[key], TYPE_TO_ID[move["type"]], move["power"],
            move["energyGain"], move["energy"], move["turns"],
        ))

    output.mkdir(parents=True, exist_ok=True)
    write_table(output, "species.csv", "species_id,base_atk,base_def,base_stamina,type_1,type_2", species_rows)
    write_table(output, "moves.csv", "move_id,type_id,power,energy_gain,energy_cost,turns", move_rows)
    write_table(output, "learnsets.csv", "species_id,move_id", sorted(learnsets))
    write_table(
        output, "builds.csv",
        "build_id,species_id,iv_atk,iv_def,iv_stamina,level_x2,cp,fast_move_id,charged_move_1_id,charged_move_2_id",
        builds,
    )
    write_table(
        output, "level_cpm.csv", "level_x2,cpm_e9",
        ((step, round(cpms[step - 2] * 10**9)) for step in range(2, MAX_LEVEL_X2 + 1)),
    )
    write_table(output, "type_effectiveness.csv", "attack_type,defense_type,exponent",
                type_effectiveness(damage_source))
    if instance == "large":
        write_table(output, "scenarios.csv", "lead_build,switch_build,closer_build,lead_shields,switch_shields,closer_shields",
                    rival_scenarios(first_build))
    print(f"{len(species_rows)} especies, {len(builds)} builds y {len(move_rows)} movimientos en {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--instance", choices=("small", "large"), default="small")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    filename = "processed_large" if args.instance == "large" else "processed"
    preprocess(args.output or ROOT / "data" / filename, args.instance)
