"""Regenerate the offline study with the CLI and the Python standard library."""
import csv
import io
from pathlib import Path
import subprocess
import sys
from xml.sax.saxutils import escape


def run(binary, *args):
    return subprocess.check_output([str(binary), *map(str, args)], text=True)


def fields(line):
    return dict(token.split("=", 1) for token in line.split())


def write_csv(path, rows):
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def first_column(binary):
    rows = []
    for ld in (64, 68, 72):
        trace = run(binary, "matrix", "--order", "column", "--ld", ld, "--verbose")
        for index, line in enumerate(trace.splitlines()[:64]):
            rows.append(dict(ld=ld, row=index, **fields(line)))
    return rows


def blocked_runs(binary):
    rows = []
    for ld in (64, 68, 72):
        for tile in (1, 2, 3, 4, 5, 8, 16, 32, 64):
            stats = fields(run(binary, "matrix", "--ld", ld, "--order", "blocked",
                               "--tile", tile, "--capacity", 1024, "--line", 16, "--ways", 1))
            rate = int(stats["misses"]) / int(stats["accesses"])
            stats["miss_rate"] = f"{rate:.12f}"
            rows.append(dict(ld=ld, order="blocked", tile=tile, capacity_bytes=1024,
                             line_bytes=16, ways=1, sets=64, **stats))
    return rows


def heatmap(rows):
    data = {(int(r["ld"]), r["order"], int(r["ways"])): float(r["miss_rate"]) for r in rows}
    if len(data) != 102 or len(rows) != 102:
        raise ValueError("incomplete or duplicate sweep rows")
    black, white, blue = "#000000", "#FFFFFF", "#B9DEFF"
    parts = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="402" viewBox="0 0 1200 402"'
        ' role="img" aria-labelledby="title desc">',
        '<title id="title">Miss rate by physical row length and associativity</title>',
        '<desc id="desc">Percent of 4,096 loads missed in a 1 KiB cache with 16-byte lines. '
        'Blue cells mark 25 percent and black cells mark 100 percent. All cells are labeled.</desc>',
        '<rect width="1200" height="402" fill="#FFFFFF"/>',
        '<g font-family="Arial, Helvetica, sans-serif">',
    ]

    def text(x, y, value, size, fill=black, weight=400, anchor="start"):
        parts.append(f'<text x="{x}" y="{y}" text-anchor="{anchor}" fill="{fill}" '
                     f'font-size="{size}" font-weight="{weight}">{escape(str(value))}</text>')

    def rect(x, y, w, h, fill):
        parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{fill}"/>')

    text(31, 48, "Miss rate by physical row length", 33, weight=700)
    text(32, 80, "64 × 64 matrix   /   4,096 loads   /   1 KiB cache   /   16 B lines", 19)
    for x, fill, label in [(885, blue, "25%"), (966, white, "Intermediate"), (1100, black, "100%")]:
        rect(x, 42, 17, 17, black)
        rect(x + 1, 43, 15, 15, fill)
        text(x + 24, 57, label, 17)
    text(32, 132, "LD (elements)", 18, weight=700)
    for ld in range(64, 81):
        text(211 + 58 * (ld - 64), 132, ld, 18, weight=700, anchor="middle")
    rect(32, 146, 1136, 1.5, black)
    for label, order, ways, y in [("Row / all ways", "row", 1, 152),
                                  ("Column / 1-way", "column", 1, 212),
                                  ("Column / 2-way", "column", 2, 270),
                                  ("Column / 4-way", "column", 4, 328)]:
        text(32, y + 33, label, 17, weight=700)
        for ld in range(64, 81):
            rate = data[ld, order, ways]
            if order == "row" and any(rate != data[ld, order, w] for w in (2, 4)):
                raise ValueError("row-order results differ across ways")
            x = 183 + 58 * (ld - 64)
            fill = black if rate == 1 else blue if rate == 0.25 else white
            rect(x, y, 56, 54, fill)
            value = f"{rate * 100:.1f}".rstrip("0").rstrip(".")
            text(x + 28, y + 33, value, 17, white if fill == black else black,
                 700 if fill != white else 400, "middle")
    rect(32, 387, 1136, 1.5, black)
    parts.append("</g></svg>")
    return "\n".join(parts) + "\n"


def main(binary, output):
    raw = run(binary, "sweep")
    rows = list(csv.DictReader(io.StringIO(raw)))
    svg = heatmap(rows)
    accesses = first_column(binary)
    tiles = blocked_runs(binary)
    output.mkdir(exist_ok=True, parents=True)
    (output / "sweep.csv").write_text(raw, encoding="utf-8")
    write_csv(output / "first_column.csv", accesses)
    write_csv(output / "blocked.csv", tiles)
    (output / "miss_rates.svg").write_text(svg, encoding="utf-8")
    print(f"{len(rows)} configurations, {len(tiles)} tiled runs, {len(accesses)} first-column loads and one heatmap in {output}")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))
