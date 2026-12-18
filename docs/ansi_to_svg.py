#!/usr/bin/env python3
# Turns coloured terminal output into an SVG for the README. Regenerate with:
#   COLORTERM=truecolor script -qc "./build/compiler --ast average.c" /dev/null | python3 docs/ansi_to_svg.py > docs/ast-output.svg

import html
import re
import sys

CHAR_W, LINE_H, FONT_SIZE, PAD, BAR = 8.4, 17, 14, 16, 30
BACKGROUND, TEXT = "#292d3e", "#a6accd"
FONT = "ui-monospace, SFMono-Regular, Menlo, Consolas, 'DejaVu Sans Mono', 'Liberation Mono', monospace"

lines = sys.stdin.read().replace("\r", "").rstrip("\n").split("\n")
rows, width = [], 0
for line in lines:
    fill, bold, col, spans = TEXT, False, 0, []
    for i, part in enumerate(re.split(r"\x1b\[([0-9;]*)m", line)):
        if i % 2:   # an escape code
            codes = part.split(";")
            if part in ("", "0"):
                fill, bold = TEXT, False
            elif codes[0] == "1":
                bold = True
            elif codes[:2] == ["38", "2"]:
                fill = "#%02x%02x%02x" % tuple(int(c) for c in codes[2:5])
        elif part:
            spans.append((col, part, fill, bold))
            col += len(part)
    rows.append(spans)
    width = max(width, col)

w = PAD * 2 + width * CHAR_W
h = BAR + PAD * 2 + len(rows) * LINE_H
out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w:.0f}" height="{h:.0f}" viewBox="0 0 {w:.0f} {h:.0f}">',
       f'<rect width="100%" height="100%" rx="8" fill="{BACKGROUND}"/>']
for i, colour in enumerate(["#ff5f56", "#ffbd2e", "#27c93f"]):
    out.append(f'<circle cx="{PAD + 6 + i * 20}" cy="{BAR // 2 + 2}" r="6" fill="{colour}"/>')
out.append(f'<g font-family="{FONT}" font-size="{FONT_SIZE}" style="white-space:pre">')
for r, spans in enumerate(rows):
    y = BAR + PAD + (r + 1) * LINE_H - 4
    for col, text, fill, bold in spans:
        weight = ' font-weight="bold"' if bold else ""
        # pinned to the character grid, so box-drawing characters line up in any font
        out.append(f'<text x="{PAD + col * CHAR_W:.1f}" y="{y}" fill="{fill}"{weight} textLength="{len(text) * CHAR_W:.1f}" '
                   f'lengthAdjust="spacingAndGlyphs" xml:space="preserve">{html.escape(text, quote=False)}</text>')
out.append("</g></svg>")
print("\n".join(out))
