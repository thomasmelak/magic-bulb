# magic-bulb

A custom interface for the Canon EOS 1100D, built on Magic Lantern.

The goal is one interface for the whole camera. The MENU, Q and INFO buttons open the new menu, quick screen and shooting screens, and Canon's own menu opens only on a long press of MENU. Canon's firmware still handles the sensor, autofocus, metering, image processing and card writing underneath.

This repository is a fork of [magiclantern_simplified](https://github.com/reticulatedpines/magiclantern_simplified), based on commit `142472e`.

## Phases

| Phase | Delivers |
| --- | --- |
| 0. Fork and build | Magic Lantern source, a reproducible 1100D build, CI, Bulb & Astro script and cropmarks |
| 1. Button takeover and new menu | MENU opens the new menu, Canon settings as native entries, Canon menu on long-press MENU |
| 2. Quick screen and shooting screens | New Q screen and INFO screens, Canon's info bar hidden |
| 3. Native features | Bulb & Astro rewritten in C, intervalometer, bracketing |
| 4. Setup and playback | Format card, date and time, playback in the same style |

## Building

With Docker, from the repository root:

```sh
tools/build-1100d.sh
```

Without Docker, on Ubuntu 24.04 or Debian:

```sh
sudo apt-get install gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi python3-docutils zip
make -C platform/1100D.105 -j4
```

Either way, the output is `platform/1100D.105/build/magiclantern.zip`. Every push also builds it on GitHub Actions. The zip is attached to the run as `magiclantern-1100D`.

## Installing

1. The camera needs Canon firmware 1.0.5, and the card must already be made bootable by the Magic Lantern installer.
2. Unzip `magiclantern.zip` onto the root of the card, replacing `autoexec.bin` and the `ML` folder.

## What phase 0 adds on top of Magic Lantern

- `scripts/astroseq.lua`: the Bulb & Astro script, under Shoot → Bulb & Astro once the `lua` module is enabled and the script is set to autorun.
- `data/cropmks/`: eight cropmarks (a thirds grid, an astro crosshair, and 2.39:1, 1.85:1, 4:3, 1:1, 4:5 and 9:16 guides). The five stock cropmarks were removed, because Magic Lantern loads at most 9.
- `tools/cropmarks/`: the cropmark generator. Run `python3 tools/cropmarks/make_cropmarks.py data/cropmks/thirds.bmp data/cropmks` to regenerate them.
- `tests/lua/sim_astroseq.py`: an off-camera test of the script against a mocked camera API. It needs `pip install lupa`.
- `docker/`, `tools/build-1100d.sh` and `.github/workflows/build-1100d.yml`: the build setup.
