"""Generate Magic Lantern cropmarks (720x480, 8-bit RLE8 BMP, ML palette indices)."""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__)); import rle

W, H = 720, 480
T, WHITE, TBLACK, RED, YELLOW = 0x00, 0x01, 0x03, 0x08, 0x0F
GRAY80 = 38 + 80 * 41 // 100

def blank(): return [[T]*W for _ in range(H)]
def hline(img, y, x0, x1, c, dash=0):
    for x in range(max(0,x0), min(W,x1)):
        if not dash or (x // dash) % 2 == 0: img[y][x] = c
def vline(img, x, y0, y1, c, dash=0):
    for y in range(max(0,y0), min(H,y1)):
        if not dash or (y // dash) % 2 == 0: img[y][x] = c
def rect_fill(img, x0, y0, x1, y1, c):
    for y in range(max(0,y0), min(H,y1)):
        for x in range(max(0,x0), min(W,x1)): img[y][x] = c
def circle(img, cx, cy, r, c):
    import math
    for a in range(0, 3600):
        t = a * math.pi / 1800
        x, y = round(cx + r*math.cos(t)), round(cy + r*math.sin(t))
        if 0 <= x < W and 0 <= y < H: img[y][x] = c
def thirds(img, x0, y0, x1, y1, c, dash=6):
    for k in (1, 2):
        vline(img, x0 + (x1-x0)*k//3, y0, y1, c, dash)
        hline(img, y0 + (y1-y0)*k//3, x0, x1, c, dash)
def outline(img, x0, y0, x1, y1, c):
    hline(img, y0, x0, x1, c); hline(img, y1-1, x0, x1, c)
    vline(img, x0, y0, y1, c); vline(img, x1-1, y0, y1, c)

def framed(ratio, frame=16/9):
    """Mask everything outside `ratio` inside a `frame`-shaped image."""
    img = blank()
    if ratio > frame:   # letterbox
        h = round(H * frame / ratio); y0 = (H - h)//2; x0, x1, y1 = 0, W, y0 + h
        rect_fill(img, 0, 0, W, y0, TBLACK); rect_fill(img, 0, y1, W, H, TBLACK)
    else:               # pillarbox
        w = round(W * ratio / frame); x0 = (W - w)//2; y0, x1, y1 = 0, x0 + w, H
        rect_fill(img, 0, 0, x0, H, TBLACK); rect_fill(img, x1, 0, W, H, TBLACK)
    thirds(img, x0, y0, x1, y1, GRAY80)
    outline(img, x0, y0, x1, y1, WHITE)
    return img

def thirds_grid():
    img = blank(); thirds(img, 0, 0, W, H, WHITE, dash=0)
    hline(img, H//2, W//2-12, W//2+13, YELLOW); vline(img, W//2, H//2-12, H//2+13, YELLOW)
    return img

def astro():
    img = blank(); cx, cy = W//2, H//2
    hline(img, cy, 0, cx-20, RED); hline(img, cy, cx+21, W, RED)
    vline(img, cx, 0, cy-20, RED); vline(img, cx, cy+21, H, RED)
    for r in (40, 110, 200): circle(img, cx, cy, r, RED)
    return img

def encode(img, palette):
    out = bytearray()
    for y in range(H-1, -1, -1):          # BMP rows are stored bottom-up
        row = img[y]; x = 0
        while x < W:
            v = row[x]; n = 1
            while x+n < W and row[x+n] == v and n < 255: n += 1
            out += bytes((n, v)); x += n
        out += b'\x00\x00'
    out += b'\x00\x01'
    off = 14 + 40 + len(palette)
    hdr = b'BM' + struct.pack('<IHHI', off + len(out), 0, 0, off)
    info = struct.pack('<IiiHHIIiiII', 40, W, H, 1, 8, 1, len(out), 2835, 2835, 256, 0)
    return hdr + info + palette + out

if __name__ == '__main__':
    ref, outdir = sys.argv[1], sys.argv[2]
    palette = rle.decode(ref)[3]
    assert len(palette) == 1024
    os.makedirs(outdir, exist_ok=True)
    marks = {
        'THIRDS':  thirds_grid(),
        'ASTRO':   astro(),
        'V239':    framed(2.39),
        'V185':    framed(1.85),
        'V4X3':    framed(4/3),
        'V1X1':    framed(1.0),
        'V4X5':    framed(4/5),
        'V9X16':   framed(9/16),
    }
    for name, img in marks.items():
        p = os.path.join(outdir, name.lower() + '.bmp')
        open(p, 'wb').write(encode(img, palette))
        w, h, back, _ = rle.decode(p)
        assert back[::-1] == img, name   # decoder reads rows in file (bottom-up) order
        print(name, os.path.getsize(p), 'bytes')
