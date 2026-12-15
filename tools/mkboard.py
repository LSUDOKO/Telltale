#!/usr/bin/env python3
"""Render docs/brand/brand-board.png: logo, palette, lamp colours, type and
the cockpit as captured on the QNX display. Needs resvg.

    tools/mkboard.py            (run from the repo root)
"""
import json, os, subprocess, tempfile

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = json.load(open(f"{R}/docs/brand/tokens.json"))
C = T["color"] if "color" in T else T["colors"]
W, H = 1600, 1060


def hexof(v):
    return v["value"] if isinstance(v, dict) else v


def swatch(x, y, w, name, hx, note, dark_text):
    fg = "#07090C" if dark_text else "#ECEFF3"
    return (f'<rect x="{x}" y="{y}" width="{w}" height="104" rx="14" fill="{hx}" stroke="#253040"/>'
            f'<text x="{x+14}" y="{y+30}" font-family="Inter" font-weight="600" font-size="17" fill="{fg}">{name}</text>'
            f'<text x="{x+14}" y="{y+90}" font-family="JetBrains Mono" font-size="14" fill="{fg}" opacity=".8">{hx.upper()}</text>'
            + (f'<text x="{x}" y="{y+128}" font-family="Inter" font-size="14" fill="#8A95A5">{note}</text>' if note else ""))


def main():
    core = [("Ink", "ink", "Canvas"), ("Graphite", "graphite", "Surfaces"), ("Panel", "panel", "Cards"),
            ("Line", "line", "Hairlines"), ("Text", "text", "Primary text"), ("Muted", "muted", "Labels"),
            ("Verified", "verified", "The only accent")]
    lamps = [("Red", "#FF3B30", "Danger · stop (ISO 2575)"), ("Amber", "#FFB000", "Warning · check soon"),
             ("Green", "#2BD96B", "Active · indicators"), ("Blue", "#2F7BFF", "High beam")]
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
         '<defs><clipPath id="shot"><rect x="760" y="64" width="776" height="466" rx="18"/></clipPath>'
         '<radialGradient id="bg" cx="0.25" cy="0" r="1"><stop offset="0" stop-color="#10151C"/><stop offset="1" stop-color="#07090C"/></radialGradient></defs>',
         f'<rect width="{W}" height="{H}" fill="url(#bg)"/>',
         '<image x="64" y="96" width="404" height="128" xlink:href="docs/brand/logo.svg"/>',
         '<text x="64" y="300" font-family="Inter" font-weight="600" font-size="40" fill="#ECEFF3" letter-spacing="-0.8">The warning light</text>',
         '<text x="64" y="350" font-family="Inter" font-weight="600" font-size="40" fill="#ECEFF3" letter-spacing="-0.8">that can’t be hidden.</text>',
         '<text x="64" y="410" font-family="Inter" font-size="19" fill="#8A95A5">A QNX 8.0 cockpit that reads its own display back and proves</text>',
         '<text x="64" y="438" font-family="Inter" font-size="19" fill="#8A95A5">every warning lamp is on the glass, whatever the infotainment does.</text>',
         '<text x="64" y="500" font-family="Inter" font-weight="500" font-size="13" fill="#4B5666" letter-spacing="1.6">BRAND BOARD · TELLTALE</text>',
         '<image x="760" y="64" width="776" height="466" clip-path="url(#shot)" xlink:href="docs/img/pro/qnx-cockpit-driving.png"/>',
         '<rect x="760" y="64" width="776" height="466" rx="18" fill="none" stroke="#253040"/>',
         '<text x="1536" y="556" text-anchor="end" font-family="JetBrains Mono" font-size="13" fill="#4B5666">captured from the QNX 8.0 display with screen_read_display</text>',
         '<text x="64" y="618" font-family="Inter" font-weight="500" font-size="13" fill="#8A95A5" letter-spacing="1.6">PALETTE</text>']
    for i, (n, k, note) in enumerate(core):
        s.append(swatch(64 + i * 146, 636, 136, n, hexof(C[k]), note, k in ("text", "verified", "muted")))
    s.append('<text x="1112" y="618" font-family="Inter" font-weight="500" font-size="13" fill="#8A95A5" letter-spacing="1.6">LAMP COLOURS — SEMANTIC ONLY</text>')
    for i, (n, hx, note) in enumerate(lamps):
        x, y = 1112 + (i % 2) * 214, 636 + (i // 2) * 70
        s.append(f'<rect x="{x}" y="{y}" width="204" height="58" rx="12" fill="#10151C" stroke="#253040"/>'
                 f'<circle cx="{x+29}" cy="{y+29}" r="13" fill="{hx}"/>'
                 f'<text x="{x+52}" y="{y+25}" font-family="Inter" font-weight="600" font-size="15" fill="#ECEFF3">{n} <tspan font-family="JetBrains Mono" font-weight="400" font-size="12" fill="#8A95A5">{hx}</tspan></text>'
                 f'<text x="{x+52}" y="{y+44}" font-family="Inter" font-size="12" fill="#8A95A5">{note}</text>')
    s += ['<text x="64" y="830" font-family="Inter" font-weight="500" font-size="13" fill="#8A95A5" letter-spacing="1.6">TYPE</text>',
          '<text x="64" y="912" font-family="Inter" font-weight="600" font-size="76" fill="#ECEFF3" letter-spacing="-1.5">Aa</text>',
          '<text x="180" y="878" font-family="Inter" font-weight="600" font-size="22" fill="#ECEFF3">Inter</text>',
          '<text x="180" y="906" font-family="Inter" font-size="15" fill="#8A95A5">SemiBold 600 headings, 400–500 UI. Tight tracking.</text>',
          '<text x="64" y="992" font-family="JetBrains Mono" font-weight="500" font-size="40" fill="#2DE2C4">148/148</text>',
          '<text x="300" y="968" font-family="Inter" font-weight="600" font-size="22" fill="#ECEFF3">JetBrains Mono</text>',
          '<text x="300" y="996" font-family="Inter" font-size="15" fill="#8A95A5">Measured numbers, logs, timings.</text>',
          '<text x="760" y="830" font-family="Inter" font-weight="500" font-size="13" fill="#8A95A5" letter-spacing="1.6">TELLTALES — ISO 2575 ICONS, START-UP CHECK ON QNX</text>',
          '<svg x="760" y="850" width="776" height="58" viewBox="0 0 1280 96" preserveAspectRatio="xMidYMid meet"><image width="1280" height="768" xlink:href="docs/img/pro/qnx-cockpit-startup.png"/></svg>',
          '<rect x="760" y="850" width="776" height="58" rx="10" fill="none" stroke="#253040"/>',
          '<image x="760" y="936" width="64" height="64" xlink:href="docs/brand/logo-mark.svg"/>',
          '<image x="840" y="952" width="32" height="32" xlink:href="docs/brand/favicon.svg"/>',
          '<image x="888" y="960" width="16" height="16" xlink:href="docs/brand/favicon.svg"/>',
          '<text x="924" y="964" font-family="Inter" font-size="15" fill="#8A95A5">Mark: a lamp ring closed by a verification tick.</text>',
          '<text x="924" y="988" font-family="Inter" font-size="15" fill="#8A95A5">Reads at 64, 32 and 16 px.</text>',
          '</svg>']
    with tempfile.NamedTemporaryFile("w", suffix=".svg", dir=R, delete=False) as f:
        f.write("\n".join(s))
    try:
        subprocess.run(["resvg", "--resources-dir", R, "--use-fonts-dir", f"{R}/docs/brand/fonts",
                        "--skip-system-fonts", f.name, f"{R}/docs/brand/brand-board.png"], check=True)
    finally:
        os.unlink(f.name)


if __name__ == "__main__":
    main()
