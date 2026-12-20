"""MealKit Engine logo (docs/TOOL_DESIGN.md section 5): the taped kit box, with a handle slot and a tape end peeling up.

    python tools/make_logo.py            -> docs/brand/*.svg, and the PNGs when rsvg-convert or inkscape is on PATH
    python tools/make_logo.py --out DIR  -> the same files in DIR

Files: logo.svg (avatar, dark square), logo-mark.svg (the box alone, transparent), social-preview.svg (1280 x 640, no text).
PNGs: avatar-512.png, avatar-256.png, social-preview.png (GitHub organisation avatar and social preview).
No letters: the logo is the box only. Drawn on a 64 x 64 grid, flat Material oranges, a dark brown 2.2-unit outline.
"""

import argparse
import os
import shutil
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DARK = "#1f1308"
INNER = "#3e1f00"
LEFT, RIGHT, TOP_A, TOP_B = "#ef6c00", "#f57c00", "#ffa726", "#ffb74d"
TAPE_TOP, TAPE_SIDE, TAPE_PEEL = "#ffe0b2", "#ffcc80", "#fff3e0"

# The box: top diamond, left face, right face (isometric, 22 wide, 12.5 half-height, 25 tall)
TOP = [(32, 7), (54, 19.5), (32, 32), (10, 19.5)]
LEFT_FACE = [(10, 19.5), (32, 32), (32, 57), (10, 44.5)]
RIGHT_FACE = [(54, 19.5), (32, 32), (32, 57), (54, 44.5)]
HEX = [TOP[0], TOP[1], RIGHT_FACE[3], RIGHT_FACE[2], LEFT_FACE[3], TOP[3]]
SEAM_A, SEAM_B = (21, 13.25), (43, 25.75)  # the lid seam, between the midpoints of two top edges


def poly(pts):
    return "M" + " L".join("%g,%g" % p for p in pts) + "Z"


def path(pts, fill):
    return '<path d="%s" fill="%s"/>' % (poly(pts), fill)


def mark(outline=DARK):
    """The box alone, in 64 x 64 units."""
    s = path(LEFT_FACE, LEFT) + path(RIGHT_FACE, RIGHT)
    s += path([TOP[0], TOP[1], SEAM_B, SEAM_A], TOP_A) + path([SEAM_A, SEAM_B, TOP[2], TOP[3]], TOP_B)
    # tape across the lid, clipped to the top face
    n = (-1.7, 3.0)
    band = [(SEAM_A[0] - n[0] - 6, SEAM_A[1] - n[1] - 3.4), (SEAM_A[0] + n[0] - 6, SEAM_A[1] + n[1] - 3.4),
            (SEAM_B[0] + n[0] + 6, SEAM_B[1] + n[1] + 3.4), (SEAM_B[0] - n[0] + 6, SEAM_B[1] - n[1] + 3.4)]
    s += '<clipPath id="mk-lid"><path d="%s"/></clipPath><g clip-path="url(#mk-lid)">%s</g>' % (poly(TOP), path(band, TAPE_TOP))
    # tape down the right face, ending in a peeling corner
    s += path([(40, 27.45), (46, 23.95), (46, 36.95), (40, 40.45)], TAPE_SIDE)
    s += path([(40, 40.4), (46, 36.9), (50.5, 42.5), (44.5, 46)], TAPE_PEEL)
    # handle slot on the left face
    s += '<rect x="-5" y="-1.6" width="10" height="3.2" rx="1.6" fill="%s" transform="matrix(1 .568 0 1 21 38)"/>' % INNER
    # outline
    s += ('<g fill="none" stroke="%s" stroke-width="2.2" stroke-linejoin="round"><path d="%s"/>'
          '<path d="M10,19.5 L32,32 L54,19.5 M32,32 L32,57"/></g>') % (outline, poly(HEX))
    return s


def avatar():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="512" height="512">'
            '<title>MealKit Engine</title><rect width="64" height="64" fill="%s"/>%s</svg>') % (DARK, mark())


def mark_only():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="512" height="512">'
            '<title>MealKit Engine</title>%s</svg>') % mark()


def social():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1280 640" width="1280" height="640">'
            '<title>MealKit Engine</title><rect width="1280" height="640" fill="%s"/>'
            '<g transform="translate(400 80) scale(7.5)">%s</g></svg>') % (DARK, mark())


def render_png(svg_path, png_path, width, height):
    if shutil.which("rsvg-convert"):
        cmd = ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", png_path, svg_path]
    elif shutil.which("inkscape"):
        cmd = ["inkscape", svg_path, "-w", str(width), "-h", str(height), "-o", png_path]
    else:
        return False
    subprocess.run(cmd, check=True)
    return True


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=os.path.join(ROOT, "docs", "brand"))
    out = parser.parse_args().out
    os.makedirs(out, exist_ok=True)
    files = {"logo.svg": avatar(), "logo-mark.svg": mark_only(), "social-preview.svg": social()}
    for name, text in files.items():
        with open(os.path.join(out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(text + "\n")
        print("wrote", os.path.join(out, name))
    pngs = [("logo.svg", "avatar-512.png", 512, 512), ("logo.svg", "avatar-256.png", 256, 256),
            ("social-preview.svg", "social-preview.png", 1280, 640)]
    done = [render_png(os.path.join(out, s), os.path.join(out, p), w, h) for s, p, w, h in pngs]
    print("wrote PNGs" if all(done) else "no rsvg-convert or inkscape on PATH: PNGs skipped")


if __name__ == "__main__":
    main()
