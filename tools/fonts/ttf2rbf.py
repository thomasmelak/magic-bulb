"""Convert a TrueType font to Magic Lantern's RBF bitmap font format.

    python3 tools/fonts/ttf2rbf.py FONT.ttf HEIGHT OUT.rbf [--name NAME]

HEIGHT is the line height in pixels. The glyphs are rendered with Pillow
and thresholded to 1 bit, since RBF has no anti-aliasing. Characters 32
to 183 are included (ASCII plus Latin-1 symbols such as the degree and
micro signs).

RBF layout (see src/rbf_font.h): a 116-byte little-endian header, a width
table of one byte per character, then one bitmap per character, rows of
ceil(maxWidth / 8) bytes, least significant bit first.
"""
import argparse, struct

from PIL import Image, ImageDraw, ImageFont

MAGIC1, MAGIC2 = 0x0DF00EE0, 0x00000003
FIRST, LAST = 32, 183
HEADER_SIZE = 4 * 2 + 64 + 4 * 11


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


def render(path, height, name):
    font, ascent = pick_size(path, height)
    glyphs, widths = [], []
    for ch in range(FIRST, LAST + 1):
        c = chr(ch)
        try:
            has = font.getmask(c).getbbox() is not None or c == ' '
        except Exception:
            has = False
        w = round(font.getlength(c)) if has else 0
        img = Image.new('L', (max(w, 1) + 4, height), 0)
        if has:
            ImageDraw.Draw(img).text((0, 0), c, font=font, fill=255)
        glyphs.append(img)
        widths.append(min(w, 255))
    max_w = max(widths)
    row = (max_w + 7) // 8
    char_size = row * height

    bitmaps = bytearray()
    for img, w in zip(glyphs, widths):
        px = img.load()
        for y in range(height):
            bits = bytearray(row)
            for x in range(min(w, img.width)):
                if px[x, y] >= 128:
                    bits[x // 8] |= 1 << (x % 8)
            bitmaps += bits

    count = LAST - FIRST + 1
    wmap = HEADER_SIZE
    cmap = wmap + count
    descent = height - ascent
    hdr = struct.pack('<ii64s11i', MAGIC1, MAGIC2, name.encode()[:63],
                      char_size, height, height, max_w, FIRST, LAST, 0, wmap, cmap, descent, 0)
    assert len(hdr) == HEADER_SIZE
    return hdr + bytes(widths) + bytes(bitmaps)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ttf')
    ap.add_argument('height', type=int)
    ap.add_argument('out')
    ap.add_argument('--name', default=None)
    a = ap.parse_args()
    data = render(a.ttf, a.height, a.name or a.out.rsplit('/', 1)[-1].split('.')[0])
    open(a.out, 'wb').write(data)
    print(a.out, len(data), 'bytes')


if __name__ == '__main__':
    main()
