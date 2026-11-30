#!/usr/bin/env python3
# Citadel -- writes the icon (assets/icon.svg) as a C string, so the program can tint it.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
"""Usage: embed_svg.py <icon.svg> <icon_svg.h>"""
import sys

svg = open(sys.argv[1], encoding="utf-8").read()
if 'fill="#2A9D57"' not in svg:
    sys.exit("embed_svg.py: the tile colour #2A9D57 is not in the icon; theme.c tints it")
lines = ['/* Made by tools/embed_svg.py from assets/icon.svg; do not edit. */',
         '#define ICON_SVG \\']
for line in svg.splitlines():
    esc = line.replace("\\", "\\\\").replace('"', '\\"')
    lines.append('\t"%s\\n" \\' % esc)
lines.append('\t""')
open(sys.argv[2], "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
