#!/bin/sh
# Assemble the landing page in build/site from site/ and the images, brand files and film in docs/.
#   site/build.sh && npx wrangler deploy        (wrangler.jsonc points at build/site)
# Screenshots: docs/img/pro/<name>.png wins when present, else the older capture in docs/img/.
set -eu
cd "$(dirname "$0")/.."
out=build/site
rm -rf "$out"
mkdir -p "$out/img" "$out/fonts" "$out/video"
cp site/index.html site/style.css site/app.js "$out/"
cp site/fonts/* "$out/fonts/"
cp docs/brand/logo-mark.svg docs/brand/favicon.svg "$out/img/"
cp docs/img/film-still.png "$out/img/"
cp docs/film/telltale-demo.mp4 docs/film/telltale-submission.mp4 "$out/video/"

# shot <served name> <pro file> [fallback in docs/img]
shot() {
  if [ -f "docs/img/pro/$2" ]; then cp "docs/img/pro/$2" "$out/img/$1"
  elif [ -n "${3:-}" ] && [ -f "docs/img/$3" ]; then cp "docs/img/$3" "$out/img/$1"
  fi
}
shot shot-startup.png  qnx-cockpit-startup.png  qnx-cockpit.png
shot shot-driving.png  qnx-cockpit-driving.png  qnx-driving.png
shot shot-overdraw.png qnx-overdraw-blocked.png qnx-overdraw-blocked.png
shot shot-crash.png    qnx-ivi-crash.png
shot shot-hog.png      qnx-hog.png
echo "site: $(du -sh "$out" | cut -f1) in $out"
