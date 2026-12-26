"""Typeset the one-page study from simulator output with ReportLab."""
import csv
from math import gcd
import os
from pathlib import Path
import sys

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.utils import simpleSplit
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

BLACK, WHITE, BLUE = "#000000", "#FFFFFF", "#B9DEFF"
W, H = A4
LEFT = 38
RIGHT = W - LEFT
WIDTH = RIGHT - LEFT
NORMAL, BOLD = "Vera", "VeraBd"
for face in (NORMAL, BOLD):
    pdfmetrics.registerFont(TTFont(face, face + ".ttf"))


def read_csv(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def render(folder, dest):
    data = {(int(r["ld"]), r["order"], int(r["ways"])): int(r["misses"])
            for r in read_csv(folder / "sweep.csv")}
    sets = {64: [], 68: [], 72: []}
    for r in read_csv(folder / "first_column.csv"):
        sets[int(r["ld"])].append(int(r["set"]))
    if len(data) != 102 or any(len(seq) != 64 for seq in sets.values()):
        raise ValueError("incomplete experiment data")
    for ld, seq in sets.items():
        if len(set(seq)) != 64 // gcd(ld // 4, 64):
            raise ValueError("observed set coverage differs from the aligned-stride model")

    dest.parent.mkdir(exist_ok=True, parents=True)
    os.environ.setdefault("SOURCE_DATE_EPOCH", str(int((folder / "sweep.csv").stat().st_mtime)))
    doc = canvas.Canvas(str(dest), pagesize=A4, invariant=1, initialFontName=NORMAL)
    doc.setTitle("Row padding and cache misses")
    doc.setAuthor("CacheLens")
    doc.setCreator("CacheLens")
    doc.setSubject("Effects of matrix row length and cache associativity on simulated miss rates")

    def text(x, y, value, size=10.2, bold=False, align="left", tracking=0):
        value = str(value)
        face = BOLD if bold else NORMAL
        width = pdfmetrics.stringWidth(value, face, size) + tracking * (len(value) - 1)
        start = x - {"left": 0, "center": width / 2, "right": width}[align]
        if start < LEFT - 0.1 or start + width > RIGHT + 0.1:
            raise ValueError(f"text outside margins at {y}: {value}")
        line = doc.beginText(start, H - y)
        line.setFont(face, size)
        line.setFillColor(HexColor(BLACK))
        line.setCharSpace(tracking)
        line.textOut(value)
        doc.drawText(line)

    def rectangle(x, y, width, height, color, outline=False):
        doc.setLineWidth(0.7)
        doc.setStrokeColor(HexColor(BLACK))
        doc.setFillColor(HexColor(color))
        doc.rect(x, H - y - height, width, height, fill=1, stroke=int(outline))

    def heading(y, value):
        text(LEFT, y, value, 14.5, True, tracking=-0.4)

    def paragraph(y, body, limit=3, size=10.2, leading=14.1):
        lines = simpleSplit(body, NORMAL, size, WIDTH)
        if len(lines) > limit:
            raise ValueError(f"text exceeds the section at {y}: {lines}")
        for index, line in enumerate(lines):
            text(LEFT, y + index * leading, line, size)

    def column_rate(ld, ways=1):
        return data[ld, "column", ways] / 4096

    # White space and type establish the hierarchy. Blue marks the controlled change.
    text(LEFT, 60, "Row padding and cache misses", 30.5, True, tracking=-0.93)
    paragraph(87, f"In a direct-mapped 1 KiB cache, adding four unused elements per row reduced the "
              f"simulated column miss rate from {column_rate(64):.0%} to {column_rate(68):.0%}. "
              f"Adding eight instead restored it to {column_rate(72):.0%}.", 2, 11.5, 16.5)

    heading(140, "Method")
    paragraph(160, "The 64 × 64 matrix stored 4-byte elements in row-major order starting at byte 0. Each run began "
              "with an empty 1 KiB cache, 16-byte lines and least recently used replacement. We varied "
              "associativity (W = 1, 2 or 4 ways), loop order (row or column) and physical row length "
              "(LD 64 to 80). Each of the 102 runs read all 4,096 elements once and skipped the padding.", 4)
    text(LEFT, 225, "a = 4(i × LD + j) bytes", 10.3, True, tracking=-0.15)
    text(LEFT + 210, 225, "0 ≤ i, j < 64", 10.3, True, "center", -0.15)
    text(RIGHT, 225, "Set index = floor(a / 16) mod (64 / W)", 10.3, True, "right", -0.15)

    heading(262, "Direct-mapped results")
    anchors = [LEFT + 7, LEFT + 105, LEFT + 201, LEFT + 284, LEFT + 389, RIGHT - 7]
    labels = ["LD", "Stride (lines)", "Sets per column", "Row misses", "Column misses", "Column miss rate"]
    for i, (x, label) in enumerate(zip(anchors, labels)):
        text(x, 284, label, 9.25, True, "left" if i == 0 else "right", -0.12)
    rectangle(LEFT, 291, WIDTH, 0.65, BLACK)
    for n, (ld, seq) in enumerate(sets.items()):
        y = 307 + 21 * n
        if ld == 68:
            rectangle(LEFT, y - 14.5, WIDTH, 21, BLUE)
        values = [ld, ld // 4, len(set(seq)), f'{data[ld, "row", 1]:,}',
                  f'{data[ld, "column", 1]:,}', f"{column_rate(ld):.0%}"]
        for i, (x, value) in enumerate(zip(anchors, values)):
            text(x, y, value, 10.3, i == 0 or i == 5, "left" if i == 0 else "right")
    rectangle(LEFT, 356, WIDTH, 0.65, BLACK)

    heading(394, "Column miss rate by associativity")
    series = [(1, BLACK), (2, BLUE), (4, WHITE)]
    for k, (ways, color) in enumerate(series):
        x = RIGHT - 178 + 61 * k
        rectangle(x, 386, 8, 8, color, ways == 4)
        text(x + 13, 394, "1 way" if ways == 1 else f"{ways} ways", 9)
    origin = LEFT + 35
    top, bottom = 418, 533
    step = (RIGHT - origin) / 17
    for tick in (0, 25, 50, 75, 100):
        y = bottom - (bottom - top) * tick / 100
        rectangle(origin, y, RIGHT - origin, 0.65, BLACK if tick == 0 else BLUE)
        text(origin - 7, y + 3, f"{tick}%", 8.5, align="right")
    for ld in range(64, 81):
        center = origin + (ld - 64 + 0.5) * step
        for k, (ways, color) in enumerate(series):
            height = (bottom - top) * column_rate(ld, ways)
            rectangle(center + (k - 1) * 6.5 - 2.6, bottom - height, 5.2, height, color, ways == 4)
        text(center, bottom + 15, ld, 8.8, align="center")
    text((origin + RIGHT) / 2, 567, "Physical row length, LD (elements)", 9.6, align="center")

    heading(603, "Interpretation")
    paragraph(623, "For aligned rows, a stride of d = LD / 4 lines visits S / gcd(S, d) sets per column, with S = 64 / W. "
              "With direct mapping at LD 64, the first 16 column loads cycle through sets 0, 16, 32 and 48 four "
              "times. At LD 68, a stride of 17 reaches every set. The next three columns reuse those lines, "
              "giving one miss per four loads.", 4)
    paragraph(690, "At LD 72, a stride of 18 reaches 32, 16 and 8 sets at 1, 2 and 4 ways. Each receives twice as many "
              "lines as it can hold, so every column load misses. At LD 65, row offsets shift by four bytes. "
              "Increasing associativity from one to four ways raises the column miss rate "
              f"from {column_rate(65):.1%} to {column_rate(65, 4):.1%}.", 3)

    heading(752, "Validation and scope")
    paragraph(772, "An independent ordered-map model reproduced the hit, miss and eviction counts for all 102 runs. "
              "The simulator models one read-only cache level and omits prefetching and timing. The results "
              "cannot establish a hardware speedup.", 3)
    doc.showPage()
    doc.save()


if __name__ == "__main__":
    render(Path(sys.argv[1]), Path(sys.argv[2]))
