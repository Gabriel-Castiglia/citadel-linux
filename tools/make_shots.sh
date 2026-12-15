#!/bin/sh
# Citadel -- the screenshots of the READMEs and the guides, taken on a virtual screen (Xvfb), so no
# window opens on the desktop. Each one is drawn by Citadel itself (--shot) from the demonstration
# conversations and memories of tools/make_demo.py, in a throw-away folder: nothing of the
# computer it runs on. Ollama is not needed: the status line and the memory preview come from the
# shot.json that make_demo.py writes, so every run draws the same pictures.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/make_shots.sh            (SCREEN=:91 by default)
set -e
cd "$(dirname "$0")/.."
mkdir -p docs/images
SCREEN="${SCREEN:-:91}"
DATA="$(mktemp -d)"
trap 'rm -rf "$DATA"' EXIT
# at scale 2, so the pictures stay sharp in the guides
run() { GDK_SCALE=2 xvfb-run -n "${SCREEN#:}" -s "-screen 0 3200x2400x24" ./build/bin/citadel --data "$DATA" "$@" 2>/dev/null; sleep 1; }
demo() { rm -rf "$DATA"/*; python3 tools/make_demo.py "$DATA" "$@"; }
for l in en es ja; do
  # the word "list" in each language (in Japanese written as UTF-8 bytes, so this file stays ASCII)
  case $l in en) q=list ;; es) q=lista ;; ja) q=$(printf '\343\203\252\343\202\271\343\203\210') ;; esac
  demo $l
  run --shot=docs/images/chat_$l.png --lang=$l --theme=light
  run --shot=docs/images/chat_dark_$l.png --lang=$l --theme=dark --accent=blue
  run --shot=docs/images/search_$l.png --lang=$l --theme=light --search=$q
  run --shot=docs/images/settings_$l.png --lang=$l --theme=light --window=settings --tab=0
  run --shot=docs/images/appearance_$l.png --lang=$l --theme=light --window=settings --tab=3
  run --shot=docs/images/about_$l.png --lang=$l --theme=light --window=about
  run --shot=docs/images/update_$l.png --lang=$l --theme=light --window=update
  run --shot=docs/images/save_$l.png --lang=$l --theme=light --window=save
  demo $l --empty
  run --shot=docs/images/welcome_$l.png --lang=$l --theme=light
done
