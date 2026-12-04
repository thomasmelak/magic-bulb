"""Build the Studio off-camera renderer and write its screens as PNGs.

    python3 tests/studio/render.py [out_dir]

Needs a host C compiler and Pillow. Run from the repository root.
"""
import os, shutil, subprocess, sys, tempfile

from PIL import Image

root = os.getcwd()
out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'build/studio-screens')
os.makedirs(out, exist_ok=True)

# ML palette indices used by Studio -> RGB
def rgb(i):
    fixed = {0x01: (255, 255, 255), 0x02: (0, 0, 0), 0x03: (0, 0, 0), 0x08: (224, 32, 32),
             0x0C: (122, 20, 20), 0x13: (255, 106, 19)}
    if i in fixed:
        return fixed[i]
    if 38 <= i <= 79:
        g = round((i - 38) * 100 / 41 * 255 / 100)
        return (g, g, g)
    return (255, 0, 255)

palette = []
for i in range(256):
    palette += rgb(i)

with tempfile.TemporaryDirectory() as tmp:
    # studio.c must not see the real src/ headers next to it
    shutil.copy('src/studio.c', tmp)
    exe = os.path.join(tmp, 'render')
    subprocess.run(['cc', '-std=gnu99', '-Wall', '-Wno-unused-function', '-o', exe,
                    '-I', 'tests/studio/stubs', '-I', 'src',
                    os.path.join(tmp, 'studio.c'), 'tests/studio/render.c', '-lm'], check=True)
    subprocess.run([exe, tmp], check=True)
    for name in sorted(os.listdir(tmp)):
        if name.endswith('.pgm'):
            img = Image.open(os.path.join(tmp, name))
            img = img.convert('P') if img.mode != 'P' else img
            p = Image.frombytes('P', img.size, img.tobytes())
            p.putpalette(palette)
            p.convert('RGB').save(os.path.join(out, name[:-4] + '.png'))
            print(os.path.join(out, name[:-4] + '.png'))
