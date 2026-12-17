"""App icons for the MealKit suite (needs Pillow: pip install pillow). docs/TOOL_DESIGN.md section 5.

    python tools/make_suite_icons.py            -> writes each tool's .ico and .png (256 px) into its sibling repo (..\\<repo>\\...)
    python tools/make_suite_icons.py --out DIR  -> writes all of them (and the editor's) into DIR instead, plus sheet.png (preview)

The editor icon (tools/make_editor_icon.py) uses the same drawing code from here.

One shape for the whole suite: every app is the same rounded tile in its own color (the top-left half one step lighter), with
one large white symbol in the middle. The color and the symbol say which app.
Drawn the Papirus way (docs/DECISIONS.md 2026-12-17): a 64 x 64 grid, flat Material colors with no gradients, every raised
shape with a hard black 20 % copy one unit lower (no blur), a one-unit white 20 % highlight along the tile's top edge, no
letters. Sizes up to 24 px use a larger, simpler symbol. Drawn at 1024 px (16 px per unit) and scaled down to each size.
"""

import argparse
import os

from PIL import Image, ImageChops, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORKSPACE = os.path.dirname(ROOT)


def workspace_path(rel):
    """rel starts with a repository's folder name: beside the engine or in a group folder of the workspace."""
    repo = rel.replace("\\", "/").split("/")[0]
    for group in ("", "modules", "samples", "tools", "web"):
        if os.path.isdir(os.path.join(WORKSPACE, group, repo)):
            return os.path.join(WORKSPACE, group, rel)
    return os.path.join(WORKSPACE, rel)


SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
SMALL_UP_TO = 24
N = 1024
U = N / 64.0
SHADOW = 0.2

# app -> (body, light): Material colors, the lighter half one step up
COLORS = {
    "MealKitEditor": ("#f57c00", "#ff9800"),
    "MealKitManager": ("#1e88e5", "#42a5f5"),
    "MkAudio": ("#43a047", "#66bb6a"),
    "MkUI": ("#8e24aa", "#ab47bc"),
    "MkRender": ("#00acc1", "#26c6da"),
    "MkQA": ("#e53935", "#ef5350"),
    "MkFx": ("#f9a825", "#fdd835"),
}
LIGHT_GRAY, MID_GRAY, SHADE_GRAY = "#e4e4e4", "#c8c8c8", "#d6d6d6"


def rgb(c):
    return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))


def p(*v):
    # Grid units -> pixels
    return [round(x * U) for x in v]


def shape(draw_fn):
    m = Image.new("L", (N, N), 0)
    draw_fn(ImageDraw.Draw(m))
    return m


def shifted(mask, units):
    out = Image.new("L", (N, N), 0)  # down without wrapping the bottom rows round to the top
    out.paste(mask, (0, round(units * U)))
    return out


def scaled(mask, alpha):
    return mask.point(lambda v: round(v * alpha))


class Box:
    """The shared tile. Symbols are drawn in grid units around the centre of the tile (g)."""

    def __init__(self, colors, small):
        self.img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
        self.small = small
        self.body, self.lid = (rgb(c) for c in colors)
        self.c, self.s = (32, 32), (1.8 if small else 1.45)
        tile = shape(lambda d: d.rounded_rectangle(p(4, 4, 60, 60), radius=round(13 * U), fill=255))
        self.raised(tile, self.body)
        corner = shape(lambda d: d.polygon(p(4, 4, 60, 4, 4, 60), fill=255))  # the lighter top-left half
        self.paint(ImageChops.multiply(tile, corner), self.lid)
        self.paint(ImageChops.subtract(tile, shifted(tile, 1)), (255, 255, 255), SHADOW)  # highlight along the tile's top

    def paint(self, mask, color, alpha=1.0):
        layer = Image.new("RGBA", (N, N), color + (0,))
        layer.putalpha(scaled(mask, alpha) if alpha != 1.0 else mask)
        self.img.alpha_composite(layer)

    def raised(self, mask, color):
        self.paint(shifted(mask, 1), (0, 0, 0), SHADOW)
        self.paint(mask, color)

    def g(self, x, y):
        return (self.c[0] + x * self.s, self.c[1] + y * self.s)

    def pts(self, seq):
        return [tuple(p(*self.g(x, y))) for x, y in seq]

    def rect(self, x0, y0, x1, y1, rad):
        a, b = self.g(x0, y0), self.g(x1, y1)
        return shape(lambda d: d.rounded_rectangle(p(a[0], a[1], b[0], b[1]), radius=round(rad * self.s * U), fill=255))

    def poly(self, seq):
        return shape(lambda d: d.polygon(self.pts(seq), fill=255))

    def circle(self, x, y, rad):
        cx, cy = self.g(x, y)
        rr = rad * self.s
        return shape(lambda d: d.ellipse(p(cx - rr, cy - rr, cx + rr, cy + rr), fill=255))

    def stroke(self, seq, width):
        wd = width * self.s
        ends = [self.g(*q) for q in (seq[0], seq[-1])]
        return shape(lambda d: (d.line(self.pts(seq), fill=255, width=round(wd * U), joint="curve"),
                                [d.ellipse(p(x - wd / 2, y - wd / 2, x + wd / 2, y + wd / 2), fill=255) for x, y in ends]))

    def mark(self, mask, color=(255, 255, 255)):
        # A raised white symbol: its own hard shadow, then the fill
        self.raised(mask, color)


# ---------------------------------------------------------------- one symbol per app


def editor(b):
    # A solid cube in three whites: the engine's 3D
    top = [(0, -11), (10, -6), (0, -1), (-10, -6)]
    left = [(-10, -6), (0, -1), (0, 11), (-10, 6)]
    right = [(10, -6), (0, -1), (0, 11), (10, 6)]
    b.paint(shifted(b.poly([(0, -11), (10, -6), (10, 6), (0, 11), (-10, 6), (-10, -6)]), 1), (0, 0, 0), SHADOW)
    for face, color in [(left, LIGHT_GRAY), (right, MID_GRAY), (top, "#ffffff")]:
        b.paint(b.poly(face), rgb(color))


def manager(b):
    # Four tiles: where projects, engines and tools are gathered
    for i in range(4):
        x, y = -11 + (i % 2) * 12, -11 + (i // 2) * 12
        b.mark(b.rect(x, y, x + 10, y + 10, 2))


def audio(b):
    # Waveform
    bars = ([(-11, 12), (-3, 22), (5, 14)], 6) if b.small else ([(-14, 8), (-8, 16), (-2, 22), (4, 14), (10, 8)], 4)
    for x, h in bars[0]:
        b.mark(b.rect(x, -h / 2, x + bars[1], h / 2, bars[1] / 2))


def ui(b):
    # A window with a title bar, a side column and content blocks
    b.mark(b.rect(-15, -11, 15, 10, 2))
    b.paint(ImageChops.multiply(b.rect(-15, -11, 15, 10, 2), b.rect(-15, -11, 15, -7, 0)), rgb(LIGHT_GRAY))
    b.paint(b.rect(-12, -4, -5, 7, 1), b.lid)
    if b.small:
        b.paint(b.rect(-3, -4, 12, 7, 1), rgb(MID_GRAY))
        return
    b.paint(b.rect(-3, -4, 12, 0, 1), rgb(MID_GRAY))
    b.paint(b.rect(-3, 2, 12, 7, 1), rgb(MID_GRAY))


def render(b):
    # A lit sphere, flat: the lit part is a white circle moved up-left and clipped to the sphere, the rest a gray crescent
    sphere = b.circle(0, 0, 12)
    b.paint(shifted(sphere, 1), (0, 0, 0), SHADOW)
    b.paint(sphere, rgb(SHADE_GRAY))
    b.paint(ImageChops.multiply(sphere, b.circle(-3, -3, 12)), (255, 255, 255))
    if not b.small:
        b.paint(b.circle(-5, -5, 2.5), b.lid, 0.25)


def qa(b):
    # A check mark
    b.mark(b.stroke([(-11, 0), (-4, 7), (11, -8)], 6 if b.small else 5))


def fx(b):
    # Sparkles: four-pointed stars, the burst a particle effect makes
    def star(cx, cy, rad, inner):
        return [(cx, cy - rad), (cx + inner, cy - inner), (cx + rad, cy), (cx + inner, cy + inner),
                (cx, cy + rad), (cx - inner, cy + inner), (cx - rad, cy), (cx - inner, cy - inner)]
    if b.small:
        b.mark(b.poly(star(0, 0, 13, 3.5)))
        return
    b.mark(b.poly(star(-3, 2, 12, 3)))
    b.mark(b.poly(star(9, -8, 5.5, 1.5)))


SYMBOLS = {"MealKitEditor": editor, "MealKitManager": manager, "MkAudio": audio, "MkUI": ui, "MkRender": render, "MkQA": qa,
           "MkFx": fx}

# Tools written by this script (the editor's .ico and .png are written by make_editor_icon.py)
TOOLS = {
    "MealKitManager": os.path.join("MealKit-Manager", "res", "MealKitManager.ico"),
    "MkAudio": os.path.join("MkAudio", "tool", "res", "MkAudio.ico"),
    "MkUI": os.path.join("MkUI", "tool", "res", "MkUI.ico"),
    "MkRender": os.path.join("MkRender", "tool", "res", "MkRender.ico"),
    "MkQA": os.path.join("MkQA", "tool", "res", "MkQA.ico"),
    "MkFx": os.path.join("MkFx", "tool", "res", "MkFx.ico"),
}
# The PNG beside each .ico (Linux: the window icon and the .desktop entry's Icon=); the Manager's own stays 128 px
PNG_SIZE = {"MealKitManager": 128}


def draw(name, small=False):
    b = Box(COLORS[name], small)
    SYMBOLS[name](b)
    return b.img


class AppIcon:
    """Both drawings of one app; at(size) picks the right one."""

    def __init__(self, name):
        self.big, self.small = draw(name), draw(name, small=True)

    def at(self, size):
        return (self.small if size <= SMALL_UP_TO else self.big).resize((size, size), Image.LANCZOS)

    def save_ico(self, path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        images = [self.at(sz) for sz in SIZES]
        images[-1].save(path, format="ICO", sizes=[(sz, sz) for sz in SIZES], append_images=images[:-1])


def sheet(icons, path):
    # Preview: every app on light and dark surfaces at 128, 64, 48, 32, 24 and 16 px
    show, cell = [128, 64, 48, 32, 24, 16], 150
    w, h = cell * len(show) * 2, cell * len(icons)
    img = Image.new("RGBA", (w, h))
    ImageDraw.Draw(img).rectangle([0, 0, w // 2, h], fill=(243, 243, 243, 255))
    ImageDraw.Draw(img).rectangle([w // 2, 0, w, h], fill=(32, 32, 32, 255))
    for row, icon in enumerate(icons.values()):
        for half in range(2):
            for i, s in enumerate(show):
                x = half * w // 2 + i * cell + (cell - s) // 2
                img.alpha_composite(icon.at(s), (x, row * cell + (cell - s) // 2))
    img.save(path)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", help="write every icon into this folder instead of the repos")
    args = parser.parse_args()
    if args.out:
        os.makedirs(args.out, exist_ok=True)
        icons = {name: AppIcon(name) for name in SYMBOLS}
        for name, icon in icons.items():
            icon.save_ico(os.path.join(args.out, name + ".ico"))
            icon.at(256).save(os.path.join(args.out, name + ".png"))
        sheet(icons, os.path.join(args.out, "sheet.png"))
        print("wrote", args.out)
        return
    for name, rel in TOOLS.items():
        out = workspace_path(rel)
        icon = AppIcon(name)
        icon.save_ico(out)
        icon.at(PNG_SIZE.get(name, 256)).save(os.path.splitext(out)[0] + ".png")
        print("wrote", out)


if __name__ == "__main__":
    main()
