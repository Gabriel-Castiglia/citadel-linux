#!/bin/sh
# Citadel -- checks the real window, on Wayland or on X11: Citadel starts with throw-away data on
# a private screen, a question is typed into its text box and sent with Enter, and the answer
# that Ollama streams must end up saved in the conversation, with the model's statistics.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/check_window.sh wayland|x11 MODEL [program]     (default build/bin/citadel)
#
# Wayland: a private Weston compositor, nested in a private virtual X screen so it has a keyboard.
# X11: a private virtual X screen (Xvfb). Both need xdotool and Ollama with MODEL installed.
# SCREEN (":91" by default) and SOCK ("wayland-citadel") choose the screen and the socket.
set -u

MODE="$1"
MODEL="$2"
APP="${3:-build/bin/citadel}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
SOCK="${SOCK:-wayland-citadel}"
SCREEN="${SCREEN:-:91}"
DATA="$(mktemp -d)"
mkdir -p "$DATA/config"
printf '[settings]\nLanguage=0\nModel=%s\nTheme=1\n' "$MODEL" > "$DATA/config/settings.ini"
APID=0 WPID=0 XPID=0

# only the processes this check started ("kill 0" would stop the check itself)
finish() {
	for p in $APID $WPID $XPID; do [ "$p" -gt 0 ] && kill "$p" 2>/dev/null; done
	rm -rf "$DATA"
	exit "$1"
}

trap 'finish 1' INT TERM
# a socket left by a compositor that was killed would take the place of the new one
rm -f "$XDG_RUNTIME_DIR/$SOCK" "$XDG_RUNTIME_DIR/$SOCK.lock"
Xvfb "$SCREEN" -screen 0 1400x1000x24 >/dev/null 2>&1 & XPID=$!
sleep 1
if [ "$MODE" = wayland ]; then
	DISPLAY=$SCREEN weston --backend=x11 --socket=$SOCK --width=1300 --height=950 >/dev/null 2>&1 & WPID=$!
	n=0; while [ ! -S "$XDG_RUNTIME_DIR/$SOCK" ] && [ $n -lt 40 ]; do sleep 0.25; n=$((n + 1)); done
	[ -S "$XDG_RUNTIME_DIR/$SOCK" ] || { echo "FAIL  Weston did not start"; finish 1; }
	WAYLAND_DISPLAY=$SOCK GDK_BACKEND=wayland DISPLAY='' "$APP" --data "$DATA" >/dev/null 2>&1 & APID=$!
	CLASS=weston                        # the keyboard goes to Weston's window, and from there to Citadel
else
	DISPLAY=$SCREEN GDK_BACKEND=x11 "$APP" --data "$DATA" >/dev/null 2>&1 & APID=$!
	CLASS=citadel
fi
sleep 4
WIN=$(DISPLAY=$SCREEN xdotool search --class $CLASS 2>/dev/null | tail -1)
[ -n "$WIN" ] || { echo "FAIL  $MODE: no window"; finish 1; }
DISPLAY=$SCREEN xdotool windowfocus --sync "$WIN" >/dev/null 2>&1
sleep 1
DISPLAY=$SCREEN xdotool type --delay 40 "What is 2 plus 2? Reply with only the number."
DISPLAY=$SCREEN xdotool key Return
n=0; while [ $n -lt 480 ]; do
	grep -qs '"tokensPerSecond"' "$DATA"/data/conversations/*.json && break
	sleep 1; n=$((n + 1))
done
if grep -qs '"tokensPerSecond"' "$DATA"/data/conversations/*.json; then
	echo "ok    $MODE: the question was typed and sent with Enter, and the streamed answer was saved"
	finish 0
fi
if ls "$DATA"/data/conversations/*.json >/dev/null 2>&1; then echo "FAIL  $MODE: the question was sent, but no answer came within 8 minutes"
else echo "FAIL  $MODE: the question was not sent"; fi
finish 1
