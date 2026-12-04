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
| Main dial | rounded rectangle with ridges | | Value |
| Cross keys | circle with four arrows | Move | Move |

## Behaviour

- MENU opens Home; SET opens a tab; MENU goes back one level; long-press MENU opens Canon's menu.
- Cross keys move the cursor; the main dial changes the value under it.
- Night red lives in the Display tab and applies to every screen, including the shooting overlays.
