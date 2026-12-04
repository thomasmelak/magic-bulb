# Menu design: Studio

The chosen look for the new interface (phase 1 onward). It combines the big type of the "Field" direction, the detail pane of "Darkroom", and a home screen of large icon tiles in the spirit of Hasselblad's X system. A Night red switch turns every screen red on black for astro work.

Mockups: open [`menu-mockups.html`](menu-mockups.html) in a browser. Direction D is Studio; A to C are the alternatives that were considered.

All sizes below are in pixels of the 720×480 BMP overlay. The LCD shows that overlay squeezed to 4:3, so each pixel is about 11% narrower than it is tall.

## Colours

Every colour comes from Magic Lantern's stock palette in `src/bmp.h`, so no palette changes are needed.

| Role | Day | Night red |
|---|---|---|
| Background | `COLOR_BLACK` | `COLOR_BLACK` |
| Text, icons | `COLOR_WHITE` | `COLOR_RED` |
| Secondary text, key hints | `COLOR_GRAY(60)` | `COLOR_DARK_RED` |
| Panels and tiles | `COLOR_GRAY(12)` | near-black red (closest dark palette entry) |
| Cursor fill | `COLOR_ORANGE` | `COLOR_DARK_RED` |
| Text on cursor | `COLOR_BLACK` | `COLOR_RED` |
| Changed-from-default value | `COLOR_ORANGE` | `COLOR_RED`, bold |

Overlays on Live View use `COLOR_TRANSPARENT_BLACK` behind the top items and a solid `COLOR_BLACK` bottom bar.

## Type

One condensed proportional font loaded from the card as an RBF font (`src/rbf_font.c`), in two weights if memory allows. Sizes: 34 tab title, 30 row label, 32 row value, 64/46/34 detail value (by length), 20 hints and status. The built-in ML fonts are the fallback.

## Screens

**Home (MENU).** Title "Menu" top left; status top right. Six 224×164 tiles in a 3×2 grid with 16 px radius, a 60 px line icon and the tab name. The cursor fills the tile orange.

**Tab page (SET from home).** Back chevron and tab title. Left column: five 62 px rows, label left and value right, cursor as a 10 px radius orange bar, thin scroll bar when there are more than five rows. Right: a 248×336 panel with the item name, the value large in orange, the previous, current and next values, and up to three lines of help.

**Quick screen (Q).** Shutter, aperture and ISO as three large tiles, an exposure-compensation scale from −3 to +3 in thirds, then six tiles: white balance, picture style, drive, AF mode, metering, quality.

**Shooting screen (INFO).** Mode chip and quality top left; shots remaining, battery icon and battery percentage top right; histogram top right; level gauge in the centre; bottom bar with shutter (the dial target, in orange), aperture, ISO and exposure compensation.

## Status bar

`M  412  [battery icon]  78%`: mode, shots remaining, battery icon, battery percentage.

Open question: the 1100D's LP-E10 battery does not report a percentage. `CONFIG_BATTERY_INFO` is off for this camera (`platform/1100D.105/internals.h`), so ML only has Canon's level bars (`battery_level_bars`). Phase 1 should check whether a finer reading is available. If not, the percentage is an estimate from the bars and should be shown in steps (100, 75, 50, 25%).

## Key hints

The footer shows the camera's own buttons, drawn as small outline glyphs with one word each:

| Glyph | Drawn as | Home | Tab page |
|---|---|---|---|
| SET | circle with "SET" | Open | Edit |
| MENU | rounded rectangle with "MENU" | Exit | Back |
| Main dial | half coin with a ridged edge | | Value |
| Cross keys | circle with four arrows | Move | Move |

## Behaviour

- MENU opens Home; SET opens a tab; MENU goes back one level. Canon's menu is never shown.
- Cross keys move the cursor; the main dial changes the value under it.
- Night red lives in the Display tab and applies to every screen, including the shooting overlays.

## Phase 1 status

Built in `src/studio.c`: Home, tab pages with the detail panel, the status bar and Night red. Screens rendered off the camera are in [`screens/`](screens/).

Differences from this spec, for now:

- **There is no way into Canon's menu.** A long press of MENU was planned, but the 1100D sends no event when MENU is released, so it can't be detected. Sensor cleaning and firmware updates are done with Magic Bulb removed from the card.
- **Font is JetBrains Mono Bold at 28 and 36 px, with smooth edges.** The 1100D screen has far fewer dots than the 720x480 overlay, so 1-bit fonts look jagged. Studio draws its own text from MBF fonts (`tools/fonts/ttf2mbf.py`, 2 bits of coverage per pixel) and blends each edge pixel to the nearest colour in the camera's palette. Files: `ML/FONTS/STUDIO28.MBF` and `STUDIO36.MBF`. Licence: SIL Open Font License 1.1 (`data/fonts/studio-OFL.txt`). If the files are missing, the stock fonts are used.
- **No footer.** On the camera the key-hint footer was too small to read and cluttered the bottom of the screen, so it was removed. The detail panel says "SET to open" where it matters, and the freed space went to taller tiles and rows.
- **The changed-from-default colour isn't shown yet.** ML entries don't record their defaults in one place.
- **Battery percentage is an estimate** from Canon's bars, in 25% steps. `BATTERY_FULL_BARS` in `src/studio.c` assumes 3 bars when full; this needs checking on the camera.
- **Metering, AF mode, quality and ALO are changed by Magic Bulb.** Only the values Canon uses on this generation of cameras are written, and only when the current value is one of them; an unexpected value is left alone. These writes need confirming on the camera.
- **Image quality, the quick screen (Q) and the shooting screen (INFO) are phase 2.**

## Phase 2: screens outside the menu

- **Shooting screen** replaces Canon's INFO screen in photo mode: mode badge, shutter / aperture / ISO in large type, the exposure scale, and chips for WB, picture style, quality, drive, metering, focus, ALO and free space. Canon keeps drawing its own screen off screen (its front buffer is held) and Magic Bulb redraws only when a value changes. ![shooting](screens/shooting.png)
- **Quick screen** (Q): the same layout with a cursor, drawn on the shooting screen itself in photo mode (no menu, so Canon's menu never opens underneath). Arrows move, the main dial changes the setting. SET also changes the setting. Canon's Q screen is never opened. ![quick](screens/quick-ec.png)
- **Live View bars**: the top and bottom info bars use the Studio colours and the smooth font. ![bars](screens/lv-bars.png)
- **No histogram, waveform or vectorscope boxes.** They cluttered Live View and showed through the menu.
- **Self-timer**: Drive offers Magic Bulb's own 2 s, 10 s and custom timers (Shoot tab → Custom timer, 3 s to 10 min), plus Canon's remote and 10 s + continuous modes. Half-press to focus, let go to start; half-press again cancels. The countdown fills the top of the shooting screen, or a panel in the middle of Live View. A full press still shoots at once, because the camera doesn't report it. ![timer](screens/timer.png)
- **Startup screen**: the logo, the name, and a copyright line with the year from the camera clock. It is drawn once, off screen, and hands over straight to the shooting screen. ![startup](screens/startup.png)

## Canon screens

Every button that opened a Canon screen while shooting now opens a Magic Bulb one:

| Button | Canon showed | Magic Bulb shows |
|---|---|---|
| MENU | Canon's menu | Home |
| Q (also in Live View) | Canon's Q screen | Quick screen |
| SET, cross keys (photo mode) | ISO, WB, drive and AF dialogs | Quick screen on that setting |
| DISP | Canon's next info screen | turns the screen off and on |
| Trash | Canon's menu (earlier test build) | nothing; deletes in playback as usual |
| Idle in photo mode | Canon's INFO screen | shooting screen |
| Live View, idle or half-pressed | Canon's icons and half-press bar | Magic Bulb's bars, with the setting the main dial changes highlighted, and its own AF frame |

These still show Canon's screen, because Magic Bulb has no replacement for them yet:

- **Playback** (and the review after a shot). Drawing images, zoom and delete is a large piece of work of its own.
- **AF point selection** (the zoom-out button). Blocking it would lose the feature.
- **Movie mode screens** (Canon's movie settings and recording overlay).
- **Warnings Canon raises itself**, such as a missing card or a full card.

