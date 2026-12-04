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

## Studio, the new interface (phase 1)

MENU opens Studio instead of Canon's menu. Home has six tiles (Shoot, Exposure, Focus, Display, Video, Card & camera), and each tab lists the settings from the matching Magic Lantern menus, with Canon settings such as drive mode at the top.

| Button | Home | Tab page |
| --- | --- | --- |
| Cross keys | Move between tiles | Up and down move; left and right change the value |
| Main dial | Move between tiles | Change the value |
| SET | Open the tab | Change the value, run the action, or open a submenu |
| Q | | The item's Q action, or open its submenu |
| MENU | Close Studio | Back one level |
| Half-press shutter | Close Studio | Close Studio |

Trash opens Canon's menu while shooting; in playback it still deletes. The 1100D sends no event when MENU is released, so the long press of MENU from the design spec can't be detected. Card & camera → Open Canon menu does the same. Card & camera → Studio interface OFF brings back the classic ML menu on Trash.

Night red (Display tab) turns every Studio screen red on black.

The screens can be rendered and the keys tested without the camera:

```sh
pip install pillow
python3 tests/studio/render.py build/studio-screens
```

The code is in `src/studio.c`. It reads and changes values through the ML menu entries themselves, so new features and modules appear in Studio without extra code.

## What phase 0 adds on top of Magic Lantern

- `scripts/astroseq.lua`: the Bulb & Astro script, under Shoot → Bulb & Astro once the `lua` module is enabled and the script is set to autorun.
- `data/cropmks/`: eight cropmarks (a thirds grid, an astro crosshair, and 2.39:1, 1.85:1, 4:3, 1:1, 4:5 and 9:16 guides). The five stock cropmarks were removed, because Magic Lantern loads at most 9.
- `tools/cropmarks/`: the cropmark generator. Run `python3 tools/cropmarks/make_cropmarks.py data/cropmks/thirds.bmp data/cropmks` to regenerate them.
- `tests/lua/sim_astroseq.py`: an off-camera test of the script against a mocked camera API. It needs `pip install lupa`.
- `docker/`, `tools/build-1100d.sh` and `.github/workflows/build-1100d.yml`: the build setup.
