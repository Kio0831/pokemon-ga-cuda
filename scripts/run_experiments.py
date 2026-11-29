"""Run paired CPU experiments and optionally matched CUDA runs on the small instance."""

import argparse
import csv
import hashlib
import json
import os
import platform
import re
import statistics
import subprocess
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
METHODS = {
    "Busqueda aleatoria": "random",
    "Voraz": "greedy",
    "Voraz + busqueda local 1-swap": "greedy_local",
    "Algoritmo genetico CPU": "ga_cpu",
    "Algoritmo genetico CUDA": "ga_cuda",
    "Enumeracion exhaustiva": "exhaustive",
}
TIMINGS = {
    "H2D tabla (ms)": "static_h2d_ms",
    "H2D poblaciones (ms)": "population_h2d_ms",
    "Kernels (ms)": "kernel_ms",
    "D2H resultados (ms)": "results_d2h_ms",
    "Evaluacion en lotes (ms)": "evaluation_batches_ms",
}
RUN_FIELDS = [
    "method", "population", "seed", "budget", "evaluations", "fitness",
    "wins", "ties", "losses", "build_ids", "total_ms", *TIMINGS.values(), "speedup",
]
HISTORY_FIELDS = [
    "method", "population", "seed", "generation", "generation_size", "evaluations",
    "best_fitness", "mean_fitness", "generation_ms",
]
HISTORY_HEADER = "generacion,poblacion,evaluaciones,mejor_fitness_acumulado,fitness_medio,tiempo_ms"


def invoke(exe, *args):
    command = [str(exe), *map(str, args)]
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode != 0:
        raise RuntimeError(f"Falló {' '.join(command)}\n{result.stderr.strip()}")
    return result.stdout.splitlines()


def read_results(lines):
    runs = []
    history = []
    for index, line in enumerate(lines):
        if line == HISTORY_HEADER:
            history = [tuple(row) for row in csv.reader(lines[index + 1:])]
            break
        if line not in METHODS:
            continue

        evaluations = int(lines[index + 1].split(": ", 1)[1])
        match = re.fullmatch(r"Fitness: .+ \((\d+) victorias, (\d+) empates, (\d+) derrotas\)", lines[index + 2])
        if not match:
            raise ValueError(f"Conteos de fitness inválidos: {lines[index + 2]}")
        wins, ties, losses = map(int, match.groups())
        builds = "|".join(row.rsplit(" ", 1)[1] for row in lines[index + 3:index + 6])
        runs.append({
            "method": METHODS[line], "evaluations": evaluations,
            "fitness": (wins + ties / 2) / (wins + ties + losses),
            "wins": wins, "ties": ties, "losses": losses, "build_ids": builds,
        })

    if not runs:
        raise ValueError("El ejecutable no devolvió resultados")
    for line in lines:
        key, _, value = line.partition(": ")
        if key in TIMINGS:
            runs[-1][TIMINGS[key]] = float(value)
    for i, line in enumerate(lines):
        if line in METHODS and i + 6 < len(lines) and lines[i + 6].startswith(("Tiempo total (ms): ", "Tiempo total del AG (ms): ")):
            row = next(row for row in runs if row["method"] == METHODS[line])
            row["total_ms"] = float(lines[i + 6].split(": ", 1)[1])
    return runs, history


def csv_table(directory, name, fields, rows):
    with (directory / name).open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require_budget(rows, budget):
    for row in rows:
        if row["evaluations"] != budget or "total_ms" not in row:
            raise ValueError(f"Corrida incompleta o no comparable: {row}")


def summary_row(method, population, runs, optimum):
    fitness = [row["fitness"] for row in runs]
    speedup = [row["speedup"] for row in runs if "speedup" in row]
    return {
        "method": method, "population": population, "runs": len(runs),
        "fitness_median": statistics.median(fitness), "fitness_best": max(fitness),
        "fitness_worst": min(fitness), "optimum_rate": sum(x == optimum for x in fitness) / len(fitness) if optimum is not None else "",
        "evaluations_per_run": runs[0]["evaluations"],
        "total_ms_median": statistics.median(row["total_ms"] for row in runs),
        "speedup_median": statistics.median(speedup) if speedup else "",
    }


def run(args):
    cpu, data, output = (path.resolve() for path in (args.cpu, args.data, args.output))
    gpu = args.cuda.resolve() if args.cuda else None
    if gpu:
        ctest = subprocess.run(
            ["ctest", "--test-dir", str(gpu.parent), "-R", "^cuda_cpu_equivalence$", "--output-on-failure"],
            cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        if ctest.returncode != 0 or re.search(r"cuda_cpu_equivalence\s+\.+\s+Passed", ctest.stdout) is None:
            raise RuntimeError(f"La prueba CUDA debe pasar en esta máquina antes de medir.\n{ctest.stdout}\n{ctest.stderr}")
    large = (data / "scenarios.csv").is_file()
    optimum = None
    exhaustive_evaluations = None
    if not large:
        optimum_rows, _ = read_results(invoke(cpu, "--exhaustive", data))
        optimum = optimum_rows[0]["fitness"]
        exhaustive_evaluations = optimum_rows[0]["evaluations"]

    all_runs, all_history = [], []
    for seed in range(args.seed_start, args.seed_start + args.runs):
        baseline_rows, _ = read_results(invoke(cpu, "--baselines", args.budget, seed, data))
        require_budget(baseline_rows, args.budget)
        all_runs.extend(dict(row, seed=seed, budget=args.budget) for row in baseline_rows)
        for population in args.populations:
            remaining = args.budget - population
            generations = (remaining + population - args.elites - 1) // (population - args.elites)
            flags = [
                args.budget, seed, data, "--population", population, "--generations", generations,
                "--tournament", args.tournament, "--crossover", args.crossover,
                "--mutation", args.mutation, "--elites", args.elites,
            ]
            cpu_rows, cpu_history = read_results(invoke(cpu, "--ga", *flags))
            require_budget(cpu_rows, args.budget)
            methods = [(cpu_rows[0], cpu_history)]
            if gpu:
                gpu_rows, gpu_history = read_results(invoke(gpu, "--ga-cuda", *flags))
                require_budget(gpu_rows, args.budget)
                host, device = cpu_rows[0], gpu_rows[0]
                compare = ("wins", "ties", "losses", "build_ids")
                if any(host[key] != device[key] for key in compare) or [x[:-1] for x in cpu_history] != [x[:-1] for x in gpu_history]:
                    raise ValueError(f"CPU y CUDA discrepan para semilla {seed}, población {population}")
                device["speedup"] = host["total_ms"] / device["total_ms"]
                methods.append((device, gpu_history))
            for row, history in methods:
                all_runs.append(dict(row, population=population, seed=seed, budget=args.budget))
                for values in history:
                    all_history.append(dict(zip(HISTORY_FIELDS, (row["method"], population, seed, *values), strict=True)))
        print(f"Semilla {seed} completada", flush=True)

    summaries, comparisons = [], []
    base = {}
    for method in ("random", "greedy", "greedy_local"):
        rows = [row for row in all_runs if row["method"] == method]
        base[method] = {row["seed"]: row["fitness"] for row in rows}
        summaries.append(summary_row(method, "", rows, optimum))
    for population in args.populations:
        for method in ("ga_cpu", "ga_cuda") if gpu else ("ga_cpu",):
            rows = [row for row in all_runs if row["method"] == method and row["population"] == population]
            summaries.append(summary_row(method, population, rows, optimum))
            differences = [row["fitness"] - base["greedy_local"][row["seed"]] for row in rows]
            comparisons.append({
                "method": method, "population": population, "runs": len(rows),
                "strict_wins": sum(d > 0 for d in differences),
                "ties": sum(d == 0 for d in differences),
                "losses": sum(d < 0 for d in differences),
                "paired_median_difference": statistics.median(differences),
            })

    output.mkdir(parents=True, exist_ok=True)
    csv_table(output, "runs.csv", RUN_FIELDS, all_runs)
    csv_table(output, "generations.csv", HISTORY_FIELDS, all_history)
    csv_table(output, "summary.csv", list(summaries[0]), summaries)
    csv_table(output, "comparison.csv", list(comparisons[0]), comparisons)
    meta = {
        "date": date.today().isoformat(), "instance": "large" if large else "small",
        "exhaustive_evaluations": exhaustive_evaluations,
        "optimum_fitness": optimum, "gpu_evaluated": gpu is not None,
        "parameters": {key: value for key, value in vars(args).items() if not isinstance(value, Path)},
        "data_sha256": {path.name: sha256(path) for path in sorted(data.glob("*.csv"))},
        "platform": platform.platform(),
        "processor": os.environ.get("PROCESSOR_IDENTIFIER") or platform.processor(),
        "cpu_executable_sha256": sha256(cpu),
        "cuda_executable_sha256": sha256(gpu) if gpu else None,
    }
    (output / "manifest.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8", newline="\n")


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpu", type=Path, required=True)
    parser.add_argument("--cuda", type=Path, help="Optional CUDA executable with registered CTest suite")
    parser.add_argument("--data", type=Path, default=ROOT / "data" / "processed")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--populations", nargs="+", type=int, default=[100, 1000, 10000, 100000])
    parser.add_argument("--budget", type=int, default=200000)
    parser.add_argument("--runs", type=int, default=30)
    parser.add_argument("--seed-start", type=int, default=1)
    parser.add_argument("--tournament", type=int, default=3)
    parser.add_argument("--crossover", type=float, default=0.80)
    parser.add_argument("--mutation", type=float, default=0.05)
    parser.add_argument("--elites", type=int, default=2)
    args = parser.parse_args()
    if (args.runs < 1 or args.seed_start < 0 or args.seed_start + args.runs > 2**32 or
        len(set(args.populations)) != len(args.populations) or args.elites < 0 or
        any(pop < 2 or pop <= args.elites or pop > args.budget for pop in args.populations) or
        args.tournament < 1 or not 0 <= args.crossover <= 1 or not 0 <= args.mutation <= 1):
        parser.error("Presupuesto, semillas, poblaciones o parámetros del AG inválidos")
    return args


if __name__ == "__main__":
    try:
        run(parse_args())
    except (OSError, RuntimeError, ValueError) as error:
        raise SystemExit(str(error)) from error
