# SPDX-License-Identifier: Apache-2.0
"""Compose the Periodic Table store images (1920x1080) and the 64x64 device icon.

Inputs: the 480x480 PPM screens written by shots.c (the app's own renderer).
Font: Inter (components/app_ptable/tools/fonts/Inter.ttf, SIL OFL 1.1).

Usage: python make_assets.py <shots-dir> <out-dir>
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
INTER = ROOT / "components" / "app_ptable" / "tools" / "fonts" / "Inter.ttf"

W, H = 1920, 1080
SCREEN = 480
CORNER_R = 60          # physical panel corner radius (native pixels)
SS = 4                 # supersampling for masks
BG = (5, 7, 10)        # the app background
TEXT = (236, 240, 244)
DIM = (146, 158, 170)

# Table geometry (pt_render.c) used to sample the real category colours.
X0, Y0, PX, PY, FGAP = 6, 64, 26, 30, 8


def font(weight, size):
    f = ImageFont.truetype(str(INTER), size)
    f.set_variation_by_axes([min(32, max(14, size)), weight])
    return f


def rounded_mask(w, h, r):
    big = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(big).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), r * SS, fill=255)
    return big.resize((w, h), Image.LANCZOS)


def background(glows=()):
    img = Image.new("RGBA", (W, H), BG + (255,))
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for box, colour, alpha in glows:
        d.ellipse(box, fill=colour + (alpha,))
    img.alpha_composite(layer.filter(ImageFilter.GaussianBlur(200)))
    return img


def shadow_paste(canvas, img, xy, blur=30, offset=22, alpha=190):
    sh = Image.new("RGBA", (img.width + 4 * blur, img.height + 4 * blur), (0, 0, 0, 0))
    a = img.getchannel("A").point(lambda v: v * alpha // 255)
    sh.paste((0, 0, 0, 255), (2 * blur, 2 * blur), a)
    canvas.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur)), (xy[0] - 2 * blur, xy[1] - 2 * blur + offset))
    canvas.alpha_composite(img, xy)


def device(screen_img, size):
    """The screen on a dark device face with a thin rim; returns (image, screen offset)."""
    pad = max(12, size * 26 // SCREEN)
    body = size + 2 * pad
    r_screen = CORNER_R * size // SCREEN
    face = Image.new("RGBA", (body * SS, body * SS), (0, 0, 0, 0))
    ImageDraw.Draw(face).rounded_rectangle((0, 0, body * SS - 1, body * SS - 1), (r_screen + pad) * SS,
                                           fill=(18, 22, 26, 255), outline=(56, 64, 72, 255), width=3 * SS)
    out = face.resize((body, body), Image.LANCZOS)
    scr = screen_img.convert("RGBA").resize((size, size), Image.LANCZOS)
    scr.putalpha(rounded_mask(size, size, r_screen))
    out.alpha_composite(scr, (pad, pad))
    return out


def load(shots, name):
    return Image.open(shots / f"{name}.ppm").convert("RGB")


def with_finger(screen, x, y):
    """Mark the touch point: a soft fingertip disc where the finger rests."""
    img = screen.convert("RGBA")
    layer = Image.new("RGBA", (SCREEN * SS, SCREEN * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    r = 22 * SS
    d.ellipse((x * SS - r, y * SS - r, x * SS + r, y * SS + r), fill=(255, 255, 255, 70),
              outline=(255, 255, 255, 200), width=2 * SS)
    img.alpha_composite(layer.resize((SCREEN, SCREEN), Image.LANCZOS))
    return img.convert("RGB")


AU_TOUCH = (278, 228)   # finger positions used in shots.c
FE_TOUCH = (200, 168)


def cell_colour(table, col, row):
    x = X0 + (col - 1) * PX + 3
    y = Y0 + ((row - 1) * PY if row <= 7 else 7 * PY + FGAP + (row - 9) * PY) + 3
    return table.getpixel((x, y))


def headline(img, label, title, sub, label_colour, y=64):
    d = ImageDraw.Draw(img)
    d.text((W // 2, y), label, font=font(700, 26), fill=label_colour, anchor="ma")
    d.text((W // 2, y + 44), title, font=font(800, 66), fill=TEXT, anchor="ma")
    d.text((W // 2, y + 134), sub, font=font(400, 30), fill=DIM, anchor="ma")


def row_of_devices(img, screens, size, y, captions, gap=44):
    n = len(screens)
    dev = [device(s, size) for s in screens]
    total = sum(dv.width for dv in dev) + gap * (n - 1)
    x = (W - total) // 2
    d = ImageDraw.Draw(img)
    for dv, cap in zip(dev, captions):
        shadow_paste(img, dv, (x, y))
        if cap:
            title, body = cap
            cx = x + dv.width // 2
            d.text((cx, y + dv.height + 34), title, font=font(700, 32), fill=TEXT, anchor="ma")
            if body:
                d.text((cx, y + dv.height + 80), body, font=font(400, 24), fill=DIM, anchor="ma")
        x += dv.width + gap


def chips(d, x, y, items, colours):
    f = font(600, 26)
    for text, col in zip(items, colours):
        w = int(d.textlength(text, font=f)) + 52
        d.rounded_rectangle((x, y, x + w, y + 50), 25, outline=(64, 74, 84), width=2)
        d.ellipse((x + 18, y + 19, x + 30, y + 31), fill=col)
        d.text((x + 38, y + 25), text, font=f, fill=TEXT, anchor="lm")
        x += w + 14


def cover(shots, out, pal):
    img = background([((980, 40, 1900, 980), pal["transition"], 60), ((1300, 500, 2100, 1300), pal["noble"], 50),
                      ((-300, 600, 600, 1400), pal["alkali"], 34)])
    table = device(with_finger(load(shots, "table_loupe_au"), *AU_TOUCH), 700)
    over = device(load(shots, "z079_p0"), 400)
    tx = W - table.width - 120
    ty = (H - table.height) // 2 - 10
    shadow_paste(img, table, (tx, ty))
    shadow_paste(img, over, (tx - 250, ty + table.height - over.height + 60), blur=34, offset=26, alpha=220)
    d = ImageDraw.Draw(img)
    x = 130
    d.text((x, 290), "PERIODIC TABLE", font=font(700, 30), fill=pal["transition"])
    d.text((x, 340), "All 118", font=font(800, 100), fill=TEXT)
    d.text((x, 454), "elements.", font=font(800, 100), fill=TEXT)
    for i, line in enumerate(("Slide across the table, open any element:",
                              "properties, electrons and its story.")):
        d.text((x, 610 + i * 46), line, font=font(400, 32), fill=DIM)
    chips(d, x, 740, ("7 colour modes", "4 pages each"), (pal["halogen"], pal["metalloid"]))
    img.convert("RGB").save(out / "cover.jpg", quality=92)
    return d


def explore(shots, out, pal):
    img = background([((300, 300, 1600, 1300), pal["metalloid"], 36)])
    headline(img, "EXPLORE", "Slide, see, lift to open", "A loupe follows your finger, clear of your hand.",
             pal["metalloid"])
    row_of_devices(img, [with_finger(load(shots, "table_loupe_fe"), *FE_TOUCH),
                         with_finger(load(shots, "table_loupe_au"), *AU_TOUCH), load(shots, "z079_p0")], 470,
                   300, [("Top rows", "the loupe moves aside"), ("Lower rows", "the loupe sits above"),
                         ("Lift", "the element opens")])
    img.convert("RGB").save(out / "02_explore.png", optimize=True)


def four_pages(shots, out, pal):
    img = background([((200, 300, 1700, 1300), pal["transition"], 36)])
    headline(img, "SWIPE UP AND DOWN", "Four pages for every element",
             "Swipe left and right for the previous and next element.", pal["transition"])
    row_of_devices(img, [load(shots, f"z079_p{p}") for p in range(4)], 400, 330,
                   [("Overview", "symbol, mass, atom"), ("Properties", "8 values, ranked"),
                    ("Electrons", "shells and orbitals"), ("Story", "discovery and uses")], gap=24)
    img.convert("RGB").save(out / "03_four_pages.png", optimize=True)


def modes(shots, out, pal):
    img = background([((100, 300, 900, 1200), pal["halogen"], 34), ((1000, 300, 1900, 1200), pal["alkaline"], 34)])
    headline(img, "TAP THE PILL", "Seven ways to colour the table",
             "Category, state, block, electronegativity, density, melting point and discovery.", pal["halogen"])
    row_of_devices(img, [load(shots, f"table_mode{m}") for m in (1, 2, 3, 6)], 400, 350,
                   [("State at 20 °C", None), ("Block", None), ("Electronegativity", None),
                    ("Discovery", None)], gap=24)
    img.convert("RGB").save(out / "04_colour_modes.png", optimize=True)


def stories(shots, out, pal):
    img = background([((200, 300, 1700, 1300), pal["lanthanide"], 34)])
    headline(img, "118 STORIES", "Who found it, and what it is for",
             "Discovery, name origin, a short story and everyday uses.", pal["lanthanide"])
    row_of_devices(img, [load(shots, "z002_p3"), load(shots, "z094_p3"), load(shots, "z047_p3")], 500, 300,
                   [("Helium", None), ("Plutonium", None), ("Silver", None)])
    img.convert("RGB").save(out / "05_stories.png", optimize=True)


def icon(table, out):
    """64x64: the table's silhouette in its real category colours."""
    s = 64 * SS
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, s - 1, s - 1), 14 * SS, fill=BG + (255,))
    pitch, cell = 3.3 * SS, 2.75 * SS
    x0 = (s - 18 * pitch + (pitch - cell)) / 2
    rows_h = 9 * pitch + 1.2 * SS
    y0 = (s - rows_h) / 2
    for col, row in cells():
        x = x0 + (col - 1) * pitch
        y = y0 + ((row - 1) * pitch if row <= 7 else 7 * pitch + 1.2 * SS + (row - 9) * pitch)
        d.rounded_rectangle((x, y, x + cell, y + cell), 0.6 * SS, fill=cell_colour(table, col, row) + (255,))
    im.resize((64, 64), Image.LANCZOS).save(out / "icon_64.png", optimize=True)


def cells():
    """(col, row) of every element cell, from the table layout."""
    out = []
    for col in (1, 18):
        out.append((col, 1))
    for row in (2, 3):
        out += [(c, row) for c in (1, 2)] + [(c, row) for c in range(13, 19)]
    for row in (4, 5, 6, 7):
        out += [(c, row) for c in range(1, 19)]
    for row in (9, 10):
        out += [(c, row) for c in range(4, 19)]
    return out


def palette(table):
    sample = {"nonmetal": (1, 1), "noble": (18, 1), "alkali": (1, 2), "alkaline": (2, 2), "metalloid": (14, 3),
              "halogen": (17, 2), "transition": (8, 4), "post": (13, 3), "lanthanide": (4, 9), "actinide": (4, 10)}
    return {k: cell_colour(table, c, r) for k, (c, r) in sample.items()}


def main():
    shots, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    table = load(shots, "table")
    pal = palette(table)
    cover(shots, out, pal)
    explore(shots, out, pal)
    four_pages(shots, out, pal)
    modes(shots, out, pal)
    stories(shots, out, pal)
    icon(table, out)


if __name__ == "__main__":
    main()
