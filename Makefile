# Citadel for Linux -- build, install and package.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   make                 build/bin/citadel, and build/libexec/citadel/install-update, the helper that
#                        installs updates (it runs from there)
#   make check           the self-test and the source audit (no display and no Ollama needed)
#   make check-ollama    the self-test with the checks against Ollama (MODEL=name to choose one)
#   make install         into $(DESTDIR)$(PREFIX), /usr/local by default
#   make shots, guides   the screenshots and the user guides (docs/)
#   make deb             out/citadel_<version>_<arch>.deb (tools/make_deb.sh)
#   make test-helper TEST_KEY=<base64 X||Y>
#                        build/test/install-update, which trusts only that P-256 key instead of the
#                        author's, to try the helper as root with test packages; never installed

PREFIX  ?= /usr/local
DESTDIR ?=
CC      ?= gcc
APP_ID  := io.github.gabriel_castiglia.Citadel
VERSION := $(shell sed -n 's/^\#define CITADEL_VERSION_STR *"\(.*\)"/\1/p' src/version.h)
DATE    := $(shell sed -n 's/^\#define CITADEL_DATE_STR *"\(.*\)"/\1/p' src/version.h)

PKGS    := gtk4 json-glib-1.0 libsoup-3.0 gnutls
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_FORTIFY_SOURCE=2 -fstack-protector-strong \
           $(shell pkg-config --cflags $(PKGS))
LDFLAGS += -Wl,-z,relro,-z,now
LDLIBS  := $(shell pkg-config --libs $(PKGS))

SRC     := $(filter-out src/install_update.c,$(wildcard src/*.c))
OBJ     := $(SRC:src/%.c=build/obj/%.o)
HELPER  := build/libexec/citadel/install-update
ICONS   := 16 24 32 48 64 128 256 512
MODEL   ?=

all: build/bin/citadel $(HELPER)

# the icon, compiled into the program so it can be tinted in the accent colour
src/icon_svg.h: assets/icon.svg tools/embed_svg.py
	python3 tools/embed_svg.py $< $@

build/obj/theme.o: src/icon_svg.h

build/obj/%.o: src/%.c src/citadel.h src/ui_strings.h src/version.h
	@mkdir -p build/obj
	$(CC) $(CFLAGS) -c $< -o $@

build/bin/citadel: $(OBJ)
	@mkdir -p build/bin
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# what pkexec runs as root to install an update: the signature code and nothing else of Citadel
$(HELPER): build/obj/install_update.o build/obj/signature.o
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $^ $(shell pkg-config --libs glib-2.0 gnutls)

# built every time, from the sources, so the key given is the one inside
test-helper:
	@test -n "$(TEST_KEY)" || { echo "usage: make test-helper TEST_KEY=<base64 of the key's X||Y>" >&2; exit 2; }
	@mkdir -p build/test
	$(CC) $(CFLAGS) -DTEST_KEY='"$(TEST_KEY)"' $(LDFLAGS) -o build/test/install-update src/install_update.c src/signature.c \
		$(shell pkg-config --libs glib-2.0 gnutls)

build/icons: assets/icon.svg
	for s in $(ICONS); do mkdir -p build/icons/$${s}x$${s}; \
		rsvg-convert -w $$s -h $$s $< -o build/icons/$${s}x$${s}/$(APP_ID).png; done
	touch $@

# the man page and the AppStream data take the version and date from src/version.h
build/%: data/%.in src/version.h
	@mkdir -p build
	sed -e 's/@VERSION@/$(VERSION)/g' -e 's/@DATE@/$(DATE)/g' $< > $@

check: all
	./build/bin/citadel --selftest=build/selftest.log; rc=$$?; cat build/selftest.log; exit $$rc
	python3 tools/audit_sources.py

check-ollama: all
	./build/bin/citadel --selftest=build/selftest-ollama.log --ollama $(if $(MODEL),--model=$(MODEL)); \
		rc=$$?; cat build/selftest-ollama.log; exit $$rc

install: all build/icons build/citadel.1 build/$(APP_ID).metainfo.xml
	install -Dm755 build/bin/citadel $(DESTDIR)$(PREFIX)/bin/citadel
	install -Dm755 $(HELPER) $(DESTDIR)$(PREFIX)/libexec/citadel/install-update
	install -Dm644 data/$(APP_ID).desktop $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop
	install -Dm644 build/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml
	install -Dm644 assets/icon.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/$(APP_ID).svg
	for s in $(ICONS); do install -Dm644 build/icons/$${s}x$${s}/$(APP_ID).png \
		$(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	install -Dm644 build/citadel.1 $(DESTDIR)$(PREFIX)/share/man/man1/citadel.1
	for f in docs/citadel_guide_en.pdf docs/citadel_guide_es.pdf docs/citadel_guide_ja.pdf; do \
		[ -f $$f ] && install -Dm644 $$f $(DESTDIR)$(PREFIX)/share/doc/citadel/$$(basename $$f) || true; done
	# straight into the system (not a package being staged): the menu and the icon show at once
	if [ -z "$(DESTDIR)" ]; then gtk-update-icon-cache -q -t -f $(PREFIX)/share/icons/hicolor 2>/dev/null || true; \
		update-desktop-database -q $(PREFIX)/share/applications 2>/dev/null || true; fi

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/citadel $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop \
	      $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/man/man1/citadel.1 \
	      $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/$(APP_ID).svg
	for s in $(ICONS); do rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	rm -rf $(DESTDIR)$(PREFIX)/share/doc/citadel $(DESTDIR)$(PREFIX)/libexec/citadel

shots: all
	sh tools/make_shots.sh

guides: shots build/icons
	python3 tools/make_guide.py

deb: all build/icons build/citadel.1 build/$(APP_ID).metainfo.xml
	sh tools/make_deb.sh $(VERSION)

clean:
	rm -rf build out src/icon_svg.h

.PHONY: all check check-ollama install uninstall shots guides deb test-helper clean
