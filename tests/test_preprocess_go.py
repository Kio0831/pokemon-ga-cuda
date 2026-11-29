import csv
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))

from preprocess_go import ROOT, combat_power, preprocess, read_snapshot, validate_build


def read_rows(path):
    with path.open(encoding="utf-8", newline="") as file:
        return [tuple(map(int, row)) for row in list(csv.reader(file))[1:]]


class GoPilotTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        pokemon, _, cls.cpms, _ = read_snapshot()
        cls.lanturn = next(row for row in pokemon if row["speciesId"] == "lanturn")

    def test_cp_limit_uses_calculated_cp(self):
        stats = (146, 137, 268)
        attacks = ("SPARK", "SURF", "THUNDERBOLT")
        eligible_ivs = (5, 15, 12)
        ineligible_ivs = (0, 3, 14)
        eligible_cp = combat_power(stats, eligible_ivs, self.cpms[54 - 2])
        ineligible_cp = combat_power(stats, ineligible_ivs, self.cpms[58 - 2])
        self.assertEqual((eligible_cp, ineligible_cp), (1500, 1501))
        validate_build(self.lanturn, eligible_ivs, 54, eligible_cp, attacks)
        with self.assertRaisesRegex(ValueError, "1501"):
            validate_build(self.lanturn, ineligible_ivs, 58, ineligible_cp, attacks)

    def test_move_from_another_species_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "cargado ilegal"):
            validate_build(self.lanturn, (5, 15, 12), 54, 1500, ("SPARK", "BRAVE_BIRD"))

    def test_offline_catalog_is_reproducible(self):
        with tempfile.TemporaryDirectory() as directory:
            first = Path(directory) / "first"
            second = Path(directory) / "second"
            with patch("socket.socket", side_effect=AssertionError("Se intentó usar la red")):
                with redirect_stdout(StringIO()):
                    preprocess(first)
                    preprocess(second)

            self.assertEqual(sorted(path.name for path in first.iterdir()),
                             ["builds.csv", "learnsets.csv", "level_cpm.csv", "moves.csv",
                              "species.csv", "type_effectiveness.csv"])
            for path in first.iterdir():
                self.assertEqual(path.read_bytes(), (second / path.name).read_bytes())
                self.assertEqual(path.read_bytes(), (ROOT / "data" / "processed" / path.name).read_bytes())

            builds = read_rows(first / "builds.csv")
            pairs = set(read_rows(first / "learnsets.csv"))
            energies = {row[0]: row[3:5] for row in read_rows(first / "moves.csv")}
            self.assertEqual([row[1] for row in builds],
                             [171, 171, 184, 184, 227, 227, 197, 197, 308, 308, 334, 334, 340, 340, 709, 709])
            self.assertEqual([row[6] for row in builds[:6]], [1500, 1489, 1499, 1497, 1500, 1476])
            self.assertTrue(all(10 <= row[6] <= 1500 for row in builds))
            for _, species_id, _, _, _, _, _, fast, charged1, charged2 in builds:
                self.assertIn((species_id, fast), pairs)
                self.assertGreater(energies[fast][0], 0)
                for charged in (charged1, charged2):
                    if charged != -1:
                        self.assertIn((species_id, charged), pairs)
                        self.assertGreater(energies[charged][1], 0)


if __name__ == "__main__":
    unittest.main()
