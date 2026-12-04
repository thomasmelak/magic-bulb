"""Build the Studio off-camera renderer and write its screens as PNGs.

    python3 tests/studio/render.py [out_dir]

Needs a host C compiler and Pillow. Run from the repository root.
"""
import os, shutil, subprocess, sys, tempfile

from PIL import Image

root = os.getcwd()
out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else 'build/studio-screens')
os.makedirs(out, exist_ok=True)

# the renderer writes the palette it used next to the images (palette.bin)

with tempfile.TemporaryDirectory() as tmp:
    # studio.c must not see the real src/ headers next to it
    shutil.copy('src/studio.c', tmp)
    exe = os.path.join(tmp, 'render')
    subprocess.run(['cc', '-std=gnu99', '-DSTUDIO_HOST', '-Wall', '-Wno-unused-function', '-o', exe,
                    '-I', 'tests/studio/stubs', '-I', 'src',
                    os.path.join(tmp, 'studio.c'), 'tests/studio/render.c', '-lm'], check=True)
    subprocess.run([exe, tmp], check=True)
    for name in sorted(os.listdir(tmp)):
        if name.endswith('.pgm'):
            img = Image.open(os.path.join(tmp, name))
            img = img.convert('P') if img.mode != 'P' else img
            p = Image.frombytes('P', img.size, img.tobytes())
            p.putpalette(list(open(os.path.join(tmp, 'palette.bin'), 'rb').read()))
            p.convert('RGB').save(os.path.join(out, name[:-4] + '.png'))
            print(os.path.join(out, name[:-4] + '.png'))
