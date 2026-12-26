"""Render the published PDF as a double-resolution GitHub README preview."""
from pathlib import Path

import pymupdf


ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / "output/pdf/CacheLens.pdf"
PREVIEW = ROOT / "docs/images/report.png"
WIDTH = 2 * 760  # Pixels for the 760 CSS-pixel image in README.md.
BORDER = 2       # PDF points outside the original page.


def main():
    with pymupdf.open(REPORT) as source, pymupdf.open() as canvas:
        if len(source) != 1:
            raise ValueError("The README preview requires a one-page report.")
        bounds = source[0].rect
        page = canvas.new_page(width=bounds.width + 2 * BORDER, height=bounds.height + 2 * BORDER)
        paper = bounds + (BORDER,) * 4
        page.draw_rect(page.rect, color=None, fill=(185 / 255, 222 / 255, 1))
        page.draw_rect(paper, color=None, fill=(1, 1, 1))
        page.show_pdf_page(paper, source, 0)
        scale = WIDTH / page.rect.width
        PREVIEW.parent.mkdir(parents=True, exist_ok=True)
        page.get_pixmap(matrix=pymupdf.Matrix(scale, scale), alpha=False).save(PREVIEW)


if __name__ == "__main__":
    main()
