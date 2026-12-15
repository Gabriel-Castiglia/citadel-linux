#!/bin/sh
# Citadel -- builds the Debian package: out/citadel_<version>_<arch>.deb
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
# Run by "make deb" after the program and the icons are built. The library dependencies are
# worked out by dpkg-shlibdeps from what the program really links against; the rest is added by
# hand: pkexec (the update installs the new package through install-update, which runs apt-get
# and dpkg-deb; every Debian system has those), the SVG loader (the icon is drawn in the
# accent colour) and, recommended, the ssh client (Ollama on another computer). Ollama itself is
# not a Debian package; the README says how to install it.
set -eu

VERSION="$1"
ARCH="$(dpkg --print-architecture)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/build/deb"
PKG="$STAGE/citadel"
OUT="$ROOT/out"

rm -rf "$STAGE"
mkdir -p "$PKG/DEBIAN" "$OUT"
make -C "$ROOT" install DESTDIR="$PKG" PREFIX=/usr >/dev/null

# stripped, as Debian expects; the man page compressed
strip --strip-unneeded --remove-section=.comment --remove-section=.note "$PKG/usr/bin/citadel" "$PKG/usr/libexec/citadel/install-update"
gzip -9n "$PKG/usr/share/man/man1/citadel.1"

# copyright and changelog, in the places and forms Debian expects
DOC="$PKG/usr/share/doc/citadel"
mkdir -p "$DOC"
cat > "$DOC/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Citadel
Source: https://github.com/Gabriel-Castiglia/citadel-linux

Files: *
Copyright: 2026 Gabriel Castiglia
License: GPL-2.0-only
 This program is free software; you can redistribute it and/or modify it under the terms of
 the GNU General Public License, version 2, as published by the Free Software Foundation.
 .
 On Debian systems, the full text of the license is in /usr/share/common-licenses/GPL-2.
EOF
DATE="$(date -R -d "$(sed -n 's/^#define CITADEL_DATE_STR *"\(.*\)"/\1/p' "$ROOT/src/version.h") 12:00")"
printf 'citadel (%s) stable; urgency=medium\n\n  * Citadel %s for Linux. See CHANGELOG.md.\n\n -- Gabriel Castiglia <gabriel.castiglia@icloud.com>  %s\n' \
	"$VERSION" "$VERSION" "$DATE" | gzip -9n > "$DOC/changelog.gz"

# the dependencies: the libraries of the program and of install-update, then what they run or load
mkdir -p "$STAGE/debian"
printf 'Source: citadel\n\nPackage: citadel\nArchitecture: any\n' > "$STAGE/debian/control"
DEPENDS="$(cd "$STAGE" && dpkg-shlibdeps -O -e"$PKG/usr/bin/citadel" -e"$PKG/usr/libexec/citadel/install-update" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
DEPENDS="$DEPENDS, pkexec, librsvg2-common"

SIZE="$(du -sk --exclude=DEBIAN "$PKG" | cut -f1)"
cat > "$PKG/DEBIAN/control" <<EOF
Package: citadel
Version: $VERSION
Architecture: $ARCH
Maintainer: Gabriel Castiglia <gabriel.castiglia@icloud.com>
Installed-Size: $SIZE
Depends: $DEPENDS
Recommends: openssh-client
Section: utils
Priority: optional
Homepage: https://github.com/Gabriel-Castiglia/citadel-linux
Description: chat with local language models served by Ollama
 Citadel is a chat window for the language models that Ollama runs on this
 computer, or on another computer of the user's through an SSH tunnel.
 Nothing written goes to a cloud service. Answers stream in as Markdown,
 with an optional Reason mode, text attachments, a search in every
 conversation, export to Markdown, and memories that the app writes and
 checks on disk. Updates are checked by the author's signature before they
 are installed. English, Spanish and Japanese; GTK 4, on Wayland and X11.
EOF

find "$PKG" -type d -exec chmod 755 {} +
find "$PKG/usr/share" -type f -exec chmod 644 {} +
DEB="$OUT/citadel_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$PKG" "$DEB" >/dev/null
echo "$DEB"
