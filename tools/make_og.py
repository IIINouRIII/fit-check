"""Draw the 1200 x 630 social card for Fit Check with Pillow.

Two boxes with a labelled gap, drawn in a simple axonometric projection.
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 1200, 630
BG = (11, 18, 32)
PANEL = (17, 26, 44)
LINE = (31, 44, 69)
TEXT = (230, 237, 243)
MUTED = (147, 162, 184)
ACCENT = (96, 165, 250)
ORANGE = (255, 159, 67)
SEAT = (120, 134, 156)
PART = (66, 133, 214)

BOLD = "C:/Windows/Fonts/segoeuib.ttf"
REG = "C:/Windows/Fonts/segoeui.ttf"

img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)

# Soft glow behind the drawing.
for r in range(260, 0, -8):
    a = int(18 * (1 - r / 260))
    d.ellipse([880 - r, 300 - r, 880 + r, 300 + r], fill=(BG[0] + a, BG[1] + a + 2, BG[2] + a + 6))

title_font = ImageFont.truetype(BOLD, 86)
sub_font = ImageFont.truetype(REG, 30)
tag_font = ImageFont.truetype(BOLD, 22)
small_font = ImageFont.truetype(REG, 22)

d.text((72, 96), "Fit ", font=title_font, fill=TEXT)
w_fit = d.textlength("Fit ", font=title_font)
d.text((72 + w_fit, 96), "Check", font=title_font, fill=ACCENT)

d.text((74, 208), "Gap and overlap between two STLs,", font=sub_font, fill=MUTED)
d.text((74, 250), "in your browser.", font=sub_font, fill=MUTED)

# Tag row.
tags = ["C++ in WebAssembly", "no upload"]
x = 74
y = 330
for t in tags:
    tw = d.textlength(t, font=tag_font)
    d.rounded_rectangle([x, y, x + tw + 32, y + 42], radius=21, outline=LINE)
    d.text((x + 16, y + 9), t, font=tag_font, fill=MUTED)
    x += tw + 46

d.text((74, 520), "smallest gap · median gap · faces inside", font=small_font, fill=MUTED)
d.text((74, 556), "github.com/IIINouRIII/fit-check", font=small_font, fill=(90, 105, 128))


def project(p, ox, oy, s):
    X, Y, Z = p
    return (ox + (X - Y) * math.cos(math.radians(30)) * s,
            oy + (X + Y) * math.sin(math.radians(30)) * s - Z * s)


def box(draw, ox, oy, s, sx, sy, sz, z0, top, left, right, edge):
    def P(X, Y, Z):
        return project((X, Y, Z), ox, oy, s)

    faces = [
        # top
        ([P(0, 0, z0 + sz), P(sx, 0, z0 + sz), P(sx, sy, z0 + sz), P(0, sy, z0 + sz)], top),
        # front-left (y = sy)
        ([P(0, sy, z0), P(sx, sy, z0), P(sx, sy, z0 + sz), P(0, sy, z0 + sz)], left),
        # front-right (x = sx)
        ([P(sx, 0, z0), P(sx, sy, z0), P(sx, sy, z0 + sz), P(sx, 0, z0 + sz)], right),
    ]
    for pts, colour in faces:
        draw.polygon(pts, fill=colour, outline=edge)
    return P


S = 11.5
ox, oy = 730, 470
seat = box(d, ox, oy, S, 12, 12, 8, 0, SEAT, (74, 86, 104), (98, 110, 130), (24, 33, 50))
part = box(d, ox, oy, S, 8, 8, 4, 12.6, PART, (52, 108, 178), (38, 86, 146), (20, 40, 74))

# Gap line between the two boxes, on the near corner.
gap_a = project((0, 0, 8), ox, oy, S)
gap_b = project((0, 0, 12.6), ox, oy, S)
d.line([gap_a, gap_b], fill=ORANGE, width=3)
d.ellipse([gap_a[0] - 5, gap_a[1] - 5, gap_a[0] + 5, gap_a[1] + 5], fill=ORANGE)
d.ellipse([gap_b[0] - 5, gap_b[1] - 5, gap_b[0] + 5, gap_b[1] + 5], fill=ORANGE)

# Callout.
label = "gap 0.100 mm"
lw = d.textlength(label, font=tag_font)
lx, ly = gap_a[0] + 22, gap_a[1] - 34
d.line([(gap_a[0] + 10, gap_a[1] - 2), (lx - 10, ly + 18)], fill=ORANGE, width=2)
d.rounded_rectangle([lx - 12, ly - 6, lx + lw + 12, ly + 36], radius=8, fill=PANEL, outline=LINE)
d.text((lx, ly), label, font=tag_font, fill=ORANGE)

out = Path(__file__).resolve().parent.parent / "docs" / "og.png"
img.save(out, optimize=True)
print("wrote", out, img.size)
