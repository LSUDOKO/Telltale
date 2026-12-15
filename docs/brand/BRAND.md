# Telltale brand guide

**Telltale.** *The warning light that can't be hidden.*

![Telltale logo](logo.svg)

![Brand board](brand-board.png)

Assets: [`logo.svg`](logo.svg) (lockup) · [`logo-mark.svg`](logo-mark.svg) (mark) ·
[`favicon.svg`](favicon.svg) (16 px) · [`logo-on-dark.svg`](logo-on-dark.svg) ·
[`logo-on-light.svg`](logo-on-light.svg) · [`tokens.json`](tokens.json) (every value below,
machine-readable) · [`brand-board.png`](brand-board.png) (rebuild with `tools/mkboard.py`).

## The idea

A car's *telltale* is its warning lamp. Telltale proves, frame by frame, that the lamp is
really on the glass. The mark says exactly that: an **instrument-lamp ring** whose glow is
**closed by a verification tick**. Lamp plus check. One glance: *this light has been checked.*

## Logo

- **Mark:** squircle tile (corner radius 27% of the side) in a graphite gradient
  (`#1A222D` to `#0B0F14`) with a 1 px lit edge; inside, a teal lamp ring that opens at
  the top right and runs straight into a tick, plus one short ray at the opening (the lamp
  is lit). A soft teal glow sits behind the ring. Stroke width is 5/64 of the tile.
- **Favicon:** the same ring and tick on a flat tile, heavier stroke (7/64), no ray, no glow.
  Use it for anything under 32 px; it reads at 16 px.
- **Wordmark:** "Telltale" in Inter SemiBold (600), tracking -0.02 em, set as outlines in the
  SVGs so no font is needed to show it. Cap height is 0.44 of the tile height.
- **Clear space:** a quarter of the tile on every side.
- **Backgrounds:** `logo-on-dark.svg` on Ink; `logo-on-light.svg` on `#F4F6F8` with an Ink
  wordmark. The tile stays dark on light backgrounds: the mark is a lit lamp and needs the dark.
- **Never:** recolour the ring (teal only), draw the mark in a lamp colour, add effects,
  stretch it, or set the wordmark in another face.

## Colour

One accent. Teal means *verified* and nothing else: the logo, the verified pill, gauge arcs,
the route line. Red, amber, green and blue are lamp colours and are never used for brand or
decoration.

| Token | Hex | Role |
|---|---|---|
| Ink | `#07090C` | deepest background, canvas |
| Graphite | `#10151C` | raised surfaces |
| Panel | `#161D26` | cards, wells, controls |
| Line | `#253040` | hairlines, borders |
| Text | `#ECEFF3` | primary text and numerals |
| Muted | `#8A95A5` | units, labels, captions |
| **Verified teal** | `#2DE2C4` | **the only accent** |

Lamp colours, ISO 2575, semantic only (`src/telltale_logic.c`):

| Lamp colour | Hex | Meaning | Lamps |
|---|---|---|---|
| Red | `#FF3B30` | stop, danger | brake, airbag, oil, battery, coolant, seat belt |
| Amber | `#FFB000` | caution, fault | ABS, engine |
| Green | `#2BD96B` | in operation | turn indicators |
| Blue | `#2F7BFF` | high beam | high beam |

## Type

- **Inter** for UI and prose: 600 for headings and numerals, 400 to 500 for text,
  upper-case labels in 500 with +0.08 em tracking.
- **JetBrains Mono** for measured numbers, logs and timings.
- Both are SIL OFL 1.1 and vendored with their licences in [`fonts/`](fonts/)
  (`Inter-var.ttf`, the static `Inter-Regular.ttf` and `Inter-SemiBold.ttf` instanced from it,
  `JetBrainsMono-Regular.ttf`, `JetBrainsMono-Medium.ttf`).
- **On the QNX display** the same faces are used: `tools/mkassets.py` bakes anti-aliased
  glyph atlases (and the ISO 2575 telltale icons in `tools/icons/`) into `src/assets.h`, so
  the target needs no font files and every frame is deterministic.
- The demo film (`host/make-film.py`) and the brand board (`tools/mkboard.py`) use the
  vendored files directly.

## On the glass

- Dark automotive theme: Ink canvas, Graphite and Panel cards, 1 px Line borders.
- Anti-aliased everything (coverage rasterizer in `src/raster.c`): text, gauges, icons, map.
- **Telltale strip:** eleven ISO 2575 icons. Lit means the exact lamp colour plus a soft halo;
  unlit is a dark ghost (`#1E2631`) so the driver learns where each lamp lives; a stale signal
  adds a yellow dot. The strip is opaque and a pure function of the lamp state, because
  `telltaled` compares the screen read back from QNX Screen against exactly this render.
- **Verified pill** in the cluster header: teal "LAMPS VERIFIED ON GLASS" with frames matched
  of frames read back and the p99 latency; amber during the start-up lamp check; red on a fault.

## Voice

Short, factual, measured. Numbers first, adjectives last. Only quote a number a log shows.
Never call a lamp safe because it was drawn, only because it was **read back and verified**.
