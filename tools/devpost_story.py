#!/usr/bin/env python3
"""Build docs/devpost-story.md: the Devpost "About the project" text.

It is the Devpost story sections from docs/devpost.md followed by the whole
README, rewritten so it renders on Devpost:
  - images point at raw.githubusercontent.com on the upstream main branch,
  - Mermaid diagrams become the PNGs in docs/img/diagrams/ (rendered from the
    same blocks; re-render them when a diagram changes),
  - relative links point at the files on GitHub,
  - the README's HTML header, <details> and <br/> become plain Markdown.

    python3 tools/devpost_story.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RAW = "https://raw.githubusercontent.com/ZINKUNO/Telltale/main"
SITE = "https://telltale-qnx.adoranto737.workers.dev"
REPO = "https://github.com/ZINKUNO/Telltale"
OUT = ROOT / "docs" / "devpost-story.md"
SKIP = ("Contents", "Judging criteria", "Repository", "Troubleshooting", "Submission checklist", "Wire formats")


def asset_url(path: str) -> str:
    path = path.lstrip("./")
    if path.startswith("docs/film/") and path.endswith(".mp4"):
        return f"{SITE}/video/{path.rsplit('/', 1)[1]}"
    if re.search(r"\.(png|gif|jpe?g|svg|webp)$", path, re.I):
        return f"{RAW}/{path}"
    if path.endswith("/"):
        return f"{REPO}/tree/main/{path}"
    return f"{REPO}/blob/main/{path}"


def is_relative(u: str) -> bool:
    return not re.match(r"^(https?:|mailto:|#)", u)


def rewrite(md: str) -> str:
    # Mermaid blocks -> rendered diagrams, in order.
    n = 0

    def mermaid(_m):
        nonlocal n
        n += 1
        p = f"docs/img/diagrams/diagram-{n}.png"
        assert (ROOT / p).exists(), f"missing {p}: render the Mermaid block"
        return f"![Diagram {n}]({RAW}/{p})\n"

    md = re.sub(r"```mermaid\n.*?```\n?", mermaid, md, flags=re.S)
    # <img src="x" alt="y"> -> ![y](url)
    def img(m):
        tag = m.group(0)
        src = re.search(r'src="([^"]+)"', tag).group(1)
        alt = (re.search(r'alt="([^"]*)"', tag) or [None, ""])[1]
        return f"![{alt}]({asset_url(src) if is_relative(src) else src})"

    md = re.sub(r"<img [^>]*>", img, md)
    md = re.sub(r"<summary>(.*?)</summary>", r"**\1**\n", md, flags=re.S)
    md = re.sub(r"</?(details|p|picture|source)[^>]*>", "", md)
    md = md.replace("<br/>", "  \n")
    # Markdown links and images with relative targets.
    md = re.sub(r"\]\(([^)\s]+)\)",
                lambda m: f"]({asset_url(m.group(1)) if is_relative(m.group(1)) else m.group(1)})", md)
    # <a href="relative"> -> absolute
    md = re.sub(r'href="([^"]+)"', lambda m: f'href="{asset_url(m.group(1)) if is_relative(m.group(1)) else m.group(1)}"', md)
    return md


def main():
    readme = (ROOT / "README.md").read_text()
    devpost = (ROOT / "docs" / "devpost.md").read_text()
    story = devpost[devpost.index("## Inspiration"):]
    body = readme[readme.index("**Telltale keeps"):]
    # Devpost caps the story at 50,000 characters: leave out the longest
    # reference sections and link to them on GitHub instead.
    kept, skipped = [], []
    for sec in re.split(r"(?m)^(?=## )", body):
        title = sec.split("\n", 1)[0][3:].strip()
        (skipped if any(title.startswith(t) for t in SKIP) else kept).append((title, sec))
    body = "".join(sec for _, sec in kept)
    body += "\n## More in the README\n\nThese sections are on GitHub, left out here for length:\n\n" + "".join(
        f"- [{t}]({REPO}#{re.sub(r'[^a-z0-9 -]', '', t.lower()).replace(' ', '-')})\n" for t, _ in skipped)
    head = f"""![Telltale: warning lights that survive the infotainment]({RAW}/docs/img/film-still.png)

# Telltale: warning lights that survive the infotainment

QNX 8.0 cockpit warning lights that stay on the glass when the infotainment crashes, hangs or
draws over them, checked against the real pixels every frame, and attacked by an AI agent.

**Code (open source, Apache-2.0):** {REPO}
**Website:** {SITE}
**Video (YouTube):** https://youtu.be/Mw6h7kmhPSQ
**Evidence logs from QNX 8.0:** {REPO}/tree/main/docs/evidence
**Safety case:** {REPO}/blob/main/docs/safety-case.md
**Codelab:** {REPO}/blob/main/docs/codelab.md

"""
    built = "\n---\n\n# The full project documentation\n\nBelow is the project README, with its pictures and diagrams; a few long reference sections are linked at the end.\n\n"
    text = rewrite(head + story + built + body)
    assert len(text) <= 50000, f"{len(text)} characters: Devpost allows 50,000"
    OUT.write_text(text)
    print(f"wrote {OUT.relative_to(ROOT)} ({len(OUT.read_text())} chars)")


if __name__ == "__main__":
    main()
