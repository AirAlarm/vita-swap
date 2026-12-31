"""Takes the LiveArea pictures from design/ and makes font.h and art.h for ui.c.
Needs Pillow; run it only after a design change, the results are kept in the project.

usage: python make_assets.py <folder with the MPLUSRounded1c .ttf files>"""
import shutil
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
DESIGN = HERE.parent.parent / "design"
FONTS = Path(sys.argv[1])
FACES = (("Medium", 20), ("Bold", 20), ("Medium", 24), ("Bold", 24), ("Bold", 36))  # the order of ui.h
HEADER = (0x09, 0x2D, 0x45)
KEYS = ("cross", "circle", "start", "select", "triangle", "square")
GAP = 60  # between two hints


def face(weight, size):
    return ImageFont.truetype(str(FONTS / f"MPLUSRounded1c-{weight}.ttf"), size, layout_engine=ImageFont.Layout.BASIC)


def middle(font):
    """From the middle of a line of text down to its baseline."""
    ascent, descent = font.getmetrics()
    return round((ascent - descent) / 2)


def key(kind):
    """A filled button with its sign cut out, as a coverage picture."""
    k, h, w = 8, 32, {"start": 84, "select": 98}.get(kind, 32)
    im = Image.new("L", (w * k, h * k), 0)
    d = ImageDraw.Draw(im)

    def cut(*points):
        d.line([v * k for p in points for v in p], fill=0, width=3 * k)
        for x, y in points:
            d.ellipse([(x - 1.5) * k, (y - 1.5) * k, (x + 1.5) * k, (y + 1.5) * k], fill=0)

    d.rounded_rectangle([0, 0, w * k - 1, h * k - 1], 16 * k, fill=255)
    if kind == "cross":
        cut((10, 10), (22, 22))
        cut((10, 22), (22, 10))
    elif kind == "circle":
        d.ellipse([7 * k, 7 * k, 25 * k, 25 * k], fill=0)
        d.ellipse([10 * k, 10 * k, 22 * k, 22 * k], fill=255)
    elif kind in ("triangle", "square"):
        if kind == "triangle":
            points = ((16, 8), (24, 23), (8, 23))
        else:
            points = ((9, 9), (23, 9), (23, 23), (9, 23))
        d.line([v * k for p in points + points[:1] for v in p], fill=0, width=3 * k)
        for x, y in points:
            d.ellipse([(x - 1.5) * k, (y - 1.5) * k, (x + 1.5) * k, (y + 1.5) * k], fill=0)
    else:
        d.text((w * k / 2, 14 * k), kind.upper(), font=face("Bold", 20 * k), fill=0, anchor="mm")
    return im.resize((w, h), Image.LANCZOS)


def rows(values, n=32):
    values = [str(v) for v in values]
    return "\n".join(",".join(values[i:i + n]) + "," for i in range(0, len(values), n))


def font_header():
    pixels, tables, middles = bytearray(), [], []

    def add(im, x, y, advance):
        row = "{%d,%d,%d,%d,%d,%d}" % (len(pixels), x, y, im.width if im else 0, im.height if im else 0, advance)
        if im:
            pixels.extend(im.tobytes())
        return row

    for weight, size in FACES:
        font = face(weight, size)
        glyphs = []
        middles.append(middle(font))
        for kind in KEYS:       # used with the hints' face only
            im = key(kind) if (weight, size) == ("Bold", 20) else None
            glyphs.append(add(im, 0, -14 - middle(font), im.width + 12 if im else 0))
        glyphs.append(add(None, 0, 0, GAP))
        for code in range(32, 127):
            ch = chr(code)
            x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
            im = None
            if x1 > x0 and y1 > y0:
                im = Image.new("L", (x1 - x0, y1 - y0), 0)
                ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
            glyphs.append(add(im, x0, y0, round(font.getlength(ch))))
        tables.append("{" + ",\n".join(glyphs) + "}")
    (HERE.parent / "font.h").write_text(
        "/* Made by assets/make_assets.py from M PLUS Rounded 1c (SIL Open Font License 1.1).\n"
        " * Glyphs: 1 cross, 2 circle, 3 START, 4 SELECT, 5 triangle, 6 square, 7 gap, then 32 to 126. x and y are\n"
        " * from the baseline, which is s_middle below the middle of the line. */\n"
        "typedef struct { int at; signed char x, y; unsigned char w, h, advance; } Glyph;\n"
        "static const signed char s_middle[%d] = {%s};\n" % (len(FACES), ",".join(map(str, middles))) +
        "static const Glyph s_glyphs[%d][%d] = {\n" % (len(FACES), len(KEYS) + 1 + 95) + ",\n".join(tables) + "};\n"
        "static const unsigned char s_pixels[] = {\n" + rows(pixels) + "\n};\n", newline="\n")


def colors(im):
    """Pixels as 0xAABBGGRR."""
    data = im.convert("RGBA").tobytes()
    return ["0x%08X" % int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data), 4)]


def art_header():
    icons = []
    for name in ("restore", "save", "undo", "report_icon"):
        im = Image.open(DESIGN / f"{name}.png")
        assert im.mode == "RGBA" and im.size == (40, 40), name
        icons.append("{\n" + rows(im.getchannel("A").tobytes(), 40) + "\n}")
    # The header has the same colour in both themes, so the emblem needs no transparency.
    emblem = Image.open(DESIGN / "menu.png").convert("RGB").crop((833, 7, 913, 87))
    assert emblem.getpixel((0, 0)) == HEADER, "the header or the emblem has moved"
    handhelds = []
    for name in ("fat", "slim"):
        im = Image.open(DESIGN / f"{name}.png")
        assert im.mode == "RGBA" and im.size == (208, 104), name
        handhelds.append("{\n" + rows(colors(im), 16) + "\n}")
    (HERE.parent / "art.h").write_text(
        "/* Made by assets/make_assets.py from design/. */\n"
        "static const unsigned char s_icons[4][40 * 40] = {\n" + ",\n".join(icons) + "};\n"
        "static const uint32_t s_emblem[80 * 80] = {\n" + rows(colors(emblem), 16) + "\n};\n"
        "static const uint32_t s_handhelds[2][208 * 104] = {\n" + ",\n".join(handhelds) + "};\n", newline="\n")


for name, size in (("icon0.png", (128, 128)), ("startup.png", (280, 158)), ("bg.png", (840, 500))):
    im = Image.open(DESIGN / name)
    assert im.mode == "P" and im.size == size, name     # the home screen wants 8-bit palette pictures
    shutil.copyfile(DESIGN / name, HERE / "sce_sys" / ("" if name == "icon0.png" else "livearea/contents") / name)
font_header()
art_header()
