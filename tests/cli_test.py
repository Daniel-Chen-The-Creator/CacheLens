"""Black-box tests. The matrix oracle derives every address independently."""
import collections
import csv
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET


BIN = Path(sys.argv.pop(1)).resolve()
ROOT = Path(__file__).resolve().parents[1]


def fields(line):
    return dict(item.split("=", 1) for item in line.split())


def oracle(ld, order, ways):
    # Byte offsets in row-major storage. OrderedDict order is oldest to newest.
    groups = [collections.OrderedDict() for _ in range(64 // ways)]
    hits = evictions = 0
    for index in range(4096):
        i, j = divmod(index, 64)
        if order == "column":
            i, j = j, i
        line = (i * ld + j) // 4
        group = groups[line % len(groups)]
        if line in group:
            hits += 1
            group.move_to_end(line)
        else:
            if len(group) == ways:
                group.popitem(last=False)
                evictions += 1
            group[line] = None
    return hits, 4096 - hits, evictions


class Cli(unittest.TestCase):
    def invoke(self, *args, stdin="", status=0):
        run = subprocess.run([str(BIN), *map(str, args)], text=True, input=stdin,
                             capture_output=True, timeout=10)
        self.assertEqual(run.returncode, status, (args, run.stderr, run.stdout[:200]))
        if status == 0:
            self.assertEqual(run.stderr, "")
        else:
            self.assertTrue(run.stderr)
        return run

    def test_help_and_errors(self):
        self.assertIn("trace", self.invoke("--help").stdout)
        for args in [[], ["unknown"], ["trace", "--ways"], ["trace", "--ways", "0"],
                     ["trace", "--capacity", "63"], ["trace", "--line", "-1"],
                     ["trace", "--capacity", "12b"], ["trace", "--ways", "3"],
                     ["trace", "--order", "row"], ["trace", "a", "b"],
                     ["matrix", "--ld", "63"], ["matrix", "--ld", str(2**64 - 1)],
                     ["matrix", "--order", "random"], ["matrix", "--verbose", "--addresses"],
                     ["matrix", "--addresses", "--line", "0"], ["sweep", "--ways", "1"]]:
            with self.subTest(args=args):
                self.invoke(*args, status=2)
        self.invoke("trace", ROOT / "examples/missing.trace", status=1)

    def test_empty_trace(self):
        for contents in ["", " \t\n\r\n"]:
            run = self.invoke("trace", "-", stdin=contents, status=2)
            self.assertIn("empty trace", run.stderr)
            self.assertEqual(fields(run.stdout), dict(accesses="0", hits="0", misses="0",
                                                      evictions="0", miss_rate="0.0000%"))

    def test_bad_lines(self):
        for token in ["-1", "1.2", "1 2", "0x", "0xgg", "1#x", str(2**64), "0x1" + "0"*16]:
            with self.subTest(token=token):
                run = self.invoke("trace", stdin="0\n \n" + token + "\n", status=2)
                self.assertIn("trace line 3", run.stderr)
                self.assertNotIn("accesses=", run.stdout)

    def test_unsigned_addresses(self):
        result = self.invoke("trace", "--verbose", "--capacity", "0x40",
                             stdin="  0xffffffffffffffff\r\n18446744073709551600\n48").stdout
        first, second, third, summary = map(fields, result.splitlines())
        self.assertEqual(first["address"], str(2**64 - 1))
        self.assertEqual(first["block"], str(2**60 - 1))
        self.assertEqual(first["tag"], str(2**58 - 1))
        self.assertEqual(first["set"], "3")
        self.assertEqual(second["result"], "hit")
        self.assertEqual(third["evicted_block"], first["block"])
        self.assertEqual(summary["misses"], "2")

    def test_example_files(self):
        trace = ROOT / "examples/conflict.trace"
        for ways, misses in [(1, "6"), (2, "2")]:
            result = self.invoke("trace", "--capacity", 64, "--ways", ways, trace)
            self.assertEqual(fields(result.stdout)["misses"], misses)
        run = self.invoke("trace", "--verbose", ROOT / "examples/lru.trace",
                          "--capacity", 64, "--ways", 2)
        rows = list(map(fields, run.stdout.splitlines()))
        self.assertEqual([r["result"] for r in rows[:-1]], ["miss","miss","hit","miss","miss"])
        self.assertEqual([r["evicted_block"] for r in rows[:-1]], ["-", "-", "-", "2", "0"])

    def test_address_replay(self):
        for order in ["row", "column"]:
            for ld in [64, 65, 68, 79]:
                args = ["matrix", "--order", order, "--ld", ld]
                addresses = self.invoke(*args, "--addresses").stdout
                self.assertEqual(len(addresses.splitlines()), 4096)
                self.assertEqual(set(map(int, addresses.splitlines())),
                                 {4 * (ld*i+j) for i in range(64) for j in range(64)})
                options = ["--capacity", 768, "--line", 8, "--ways", 3]
                self.assertEqual(self.invoke("trace", *options, stdin=addresses).stdout,
                                 self.invoke(*args, *options).stdout)

    def test_blocked_order(self):
        self.invoke("matrix", "--tile", 4, status=2)
        for tile in (0, 65):
            self.invoke("matrix", "--order", "blocked", "--tile", tile, status=2)
        for tile in (1, 3, 4, 8, 37, 64):
            args = ["matrix", "--ld", 68, "--order", "blocked", "--tile", tile]
            trace = self.invoke(*args, "--addresses").stdout
            expected = [4 * (68*i + j)
                        for r in range(0, 64, tile) for c in range(0, 64, tile)
                        for j in range(c, min(c+tile, 64)) for i in range(r, min(r+tile, 64))]
            self.assertEqual(list(map(int, trace.splitlines())), expected)
            self.assertEqual(self.invoke("trace", stdin=trace).stdout, self.invoke(*args).stdout)

    def test_study_files(self):
        with tempfile.TemporaryDirectory(dir=BIN.parent) as folder:
            output = Path(folder)
            subprocess.run([sys.executable, str(ROOT / "tools/study.py"), str(BIN), folder],
                           check=True, capture_output=True, timeout=30)
            with (output / "first_column.csv").open(newline="") as file:
                columns = list(csv.DictReader(file))
            self.assertEqual(len(columns), 192)
            for ld in (64, 68, 72):
                old = {}
                subset = [r for r in columns if int(r["ld"]) == ld]
                self.assertEqual(len(subset), 64)
                for i, item in enumerate(subset):
                    block = ld * i // 4
                    tag, slot = divmod(block, 64)
                    self.assertEqual(item, dict(ld=str(ld), row=str(i), address=str(4*ld*i),
                                                block=str(block), set=str(slot), tag=str(tag),
                                                result="miss", evicted_block=old.get(slot, "-")))
                    old[slot] = str(block)

            with (output / "blocked.csv").open(newline="") as file:
                tiles = list(csv.DictReader(file))
            expected = {(ld, t) for ld in (64, 68, 72) for t in (1, 2, 3, 4, 5, 8, 16, 32, 64)}
            for row in tiles:
                ld, tile = int(row["ld"]), int(row["tile"])
                expected.remove((ld, tile))
                # Sort the logical cells by their tile and their position inside it.
                cells = [(i, j) for i in range(64) for j in range(64)]
                cells.sort(key=lambda p: (p[0] // tile, p[1] // tile, p[1], p[0]))
                saved, misses, evictions = {}, 0, 0
                for i, j in cells:
                    block = (ld * i + j) // 4
                    slot = block % 64
                    if saved.get(slot) != block:
                        misses += 1
                        evictions += int(slot in saved)
                        saved[slot] = block
                self.assertEqual(int(row["misses"]), misses)
                self.assertEqual(int(row["hits"]), 4096 - misses)
                self.assertEqual(int(row["evictions"]), evictions)
                self.assertEqual(float(row["miss_rate"]), misses / 4096)
            self.assertFalse(expected)

            chart = ET.parse(output / "miss_rates.svg").getroot()
            self.assertEqual(chart.tag, "{http://www.w3.org/2000/svg}svg")
            self.assertIn("Miss rate", "".join(chart.itertext()))

    def test_entire_sweep_against_oracle(self):
        data = list(csv.DictReader(io.StringIO(self.invoke("sweep").stdout)))
        expected = {(n, order, ways) for n in range(64, 81)
                    for order in ("row", "column") for ways in (1, 2, 4)}
        self.assertEqual(len(data), len(expected))
        for row in data:
            ld, order, ways = int(row["ld"]), row["order"], int(row["ways"])
            expected.remove((ld, order, ways))
            with self.subTest(ld=ld, order=order, ways=ways):
                self.assertEqual(int(row["capacity_bytes"]), 1024)
                self.assertEqual(int(row["line_bytes"]), 16)
                self.assertEqual(int(row["sets"]), 64 // ways)
                self.assertEqual(int(row["accesses"]), 4096)
                hits, misses, evictions = oracle(ld, order, ways)
                self.assertEqual(int(row["hits"]), hits)
                self.assertEqual(int(row["misses"]), misses)
                self.assertEqual(int(row["evictions"]), evictions)
                self.assertAlmostEqual(float(row["miss_rate"]), misses / 4096, places=11)
        self.assertFalse(expected)


if __name__ == "__main__":
    unittest.main(verbosity=2)
