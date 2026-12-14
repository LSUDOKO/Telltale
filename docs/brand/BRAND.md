# Telltale brand guide

**Telltale** — *warning lights that survive the infotainment.*

![Telltale logo](logo.svg)

Assets: [`logo.svg`](logo.svg) (lockup) · [`logo-mark.svg`](logo-mark.svg) (mark only) ·
[`favicon.svg`](favicon.svg) (16 px-safe) · [`brand-board.png`](brand-board.png) (identity board).

## The idea

A car’s *telltale* is its warning lamp. Telltale the product **watches those lamps** —
so the mark fuses the two words of the job: an **eye** (verified on the glass, every frame)
whose **pupil is a warning lamp** (signal cyan). One glance says: *something is watching
your warning lights.*

## Logo construction

- Squircle tile (radius ≈ 27% of size), deep-navy vertical gradient, 2 px glass edge,
  top sheen — the same “liquid glass” material as the cockpit UI.
- Eye lens: symmetric pointed oval, white stroke.
- Pupil: signal-cyan disc with a small white specular dot.
- Wordmark: bold, wide-tracked caps (`TELLTALE`); tagline in muted steel, tracked wider.

Rules: keep clear space = pupil diameter on all sides; never recolor the pupil;
minimum size 16 px (use `favicon.svg` below 32 px); on light backgrounds keep the
dark tile — the mark is a dark object by design.

## Colour

Single accent discipline. Cyan is the brand; red/amber/green/blue are reserved
for road-legal lamp meanings and nothing else.

| Token | Hex | Role | Code |
|---|---|---|---|
| Canvas | `#05080F` | deepest background | `TT_BR_C_CANVAS` |
| Panel top / bottom | `#0E1A2E` / `#080E1A` | glass panel gradient | `TT_BR_PANEL_TOP/BOT` |
| Glass edge | `#243650` | 1 px lit panel border | `TT_BR_EDGE` |
| Lamp well | `#0D1626` | warning-light well fill | `TT_BR_WELL` (see `src/strip.c`) |
| Text | `#EEF4FB` | primary labels & digits | `TT_BR_TEXT` |
| Muted | `#8494AB` | secondary labels, units | `TT_BR_MUTED` |
| Signal cyan | `#38BDF8` | **the** accent: brand, gauges, verified state | `TT_BR_ACCENT` |
| OK green | `#2EE66B` | verified pill dot | `TT_BR_OK` |
| Warn amber | `#FFAA00` | stale/starting state | `TT_BR_WARN` |
| Bad red | `#FF2E4D` | fault state | `TT_BR_BAD` |

Lamp colours themselves (`src/telltale_logic.c` `tt_color_rgba`) are unchanged automotive
convention: red = stop/fault, amber = caution, green = indicating, blue = high beam.
They are functional colour, never decoration; every lamp also carries a printed name.

## Typography

- **On glass (QNX):** the built-in 5×7 bitmap (`src/raster.c`) — no font files on the
  target, deterministic pixels. Wide-tracked caps for labels (`tt_text_spaced`),
  7-segment for speed (`tt_seg_number`). Apple-like hierarchy is achieved with
  weight-by-colour and spacing, not with a font swap.
- **Off glass (docs, film captions, web):** system sans — `-apple-system / "SF Pro Display" /
  "Segoe UI" / Roboto` — bold display, tracked caps labels, mono for measured numbers.
  No webfont dependency anywhere.

## Liquid Glass, honestly

Apple’s Liquid Glass exists only on Apple platforms; what Telltale renders on QNX Screen
is a **software-renderer approximation**: layered opaque gradients, a 1 px light edge,
a top sheen that fades down the panel (`tt_glass_panel`), squircle corners
(`tt_rrect`), and soft alpha-blended glows (`tt_blend`). It is fully opaque and
deterministic, which the pixel-verification depends on — `telltaled` compares the
read-back strip against this exact render, so translucency over unknown layers
would break the safety check. Glass here is a *material*, not transparency.

## Voice

Short, factual, measured. Numbers first, adjectives last. Never claim a frame is
safe because it was drawn — only because it was **read back and verified**.
