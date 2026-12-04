"""Convert a TrueType font to Magic Bulb's smooth bitmap font format (MBF).

    python3 tools/fonts/ttf2mbf.py FONT.ttf HEIGHT OUT.mbf [--last N]

HEIGHT is the line height in pixels. Unlike RBF, MBF keeps the font's
anti-aliasing: every pixel has 4 levels of coverage (2 bits), which the
camera blends between the text and background colours.

Characters 32 to 183 are included (ASCII plus Latin-1 symbols such as
the degree and micro signs); --last 126 keeps plain ASCII only, which
halves the size of a large font used just for numbers.

Layout, all little-endian:
    char[4]  magic "MBF1"
    u16      height, ascent, first, last, max_width, row_bytes
    u8       width[last - first + 1]
    bitmaps: one per character, height rows of row_bytes bytes;
             pixel x of a row is bits (x % 4) * 2 .. +1 of byte x / 4
"""
import argparse, struct

from PIL import Image, ImageDraw, ImageFont

FIRST, LAST = 32, 183


def pick_size(path, height):
    """largest point size whose ascent + descent fits the line height"""
    size = height
    while size > 4:
        f = ImageFont.truetype(path, size)
        a, d = f.getmetrics()
        if a + d <= height:
            return f, a
        size -= 1
    raise SystemExit('height too small')


def convert(path, height, last=LAST):
    font, ascent = pick_size(path, height)
    glyphs, widths = [], []
    for ch in range(FIRST, last + 1):
        c = chr(ch)
        try:
            has = font.getmask(c).getbbox() is not None or c == ' '
        except Exception:
            has = False
        w = round(font.getlength(c)) if has else 0
        img = Image.new('L', (max(w, 1), height), 0)
        if has:
            ImageDraw.Draw(img).text((0, 0), c, font=font, fill=255)
        glyphs.append(img)
        widths.append(min(w, 255))

    max_w = max(widths)
    row = (max_w * 2 + 7) // 8
    bitmaps = bytearray()
    for img, w in zip(glyphs, widths):
        px = img.load()
        for y in range(height):
            bits = bytearray(row)
            for x in range(min(w, img.width)):
                level = (px[x, y] * 3 + 127) // 255
                bits[x // 4] |= level << ((x % 4) * 2)
            bitmaps += bits

    hdr = b'MBF1' + struct.pack('<6H', height, ascent, FIRST, last, max_w, row)
    return hdr + bytes(widths) + bytes(bitmaps)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ttf')
    ap.add_argument('height', type=int)
    ap.add_argument('out')
    ap.add_argument('--last', type=int, default=LAST)
    a = ap.parse_args()
    data = convert(a.ttf, a.height, a.last)
    with open(a.out, 'wb') as f:
        f.write(data)
    print(a.out, len(data), 'bytes')


if __name__ == '__main__':
    main()
