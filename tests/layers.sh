#!/bin/sh
# Checks the N / N.1 tag layers on a private Xvfb display, never on the real one.
# usage: tests/layers.sh [old-dwm]
#   old-dwm  start with this binary and restart into ./dwm, as a live upgrade does
set -eu
cd "$(dirname "$0")/.."

tmp=$(mktemp -d)
xvfb='' wm='' terms=''
trap 'kill $terms $wm $xvfb 2>/dev/null || :; rm -rf "$tmp"' EXIT

Xvfb -displayfd 3 -screen 0 1600x900x24 3>"$tmp/display" 2>/dev/null &
xvfb=$!
n=0
until [ -s "$tmp/display" ]; do
	n=$((n + 1)); [ $n -lt 50 ] || { echo "Xvfb did not start"; exit 1; }
	sleep 0.1
done
DISPLAY=:$(cat "$tmp/display"); export DISPLAY
unset WINDOWID XAUTHORITY

cp "${1:-./dwm}" "$tmp/dwm"
"$tmp/dwm" 2>"$tmp/log" &
wm=$!
sleep 0.5

key() { xdotool key "$1"; sleep 0.2; }
open() {
	st -T "$1" -e sleep 300 2>/dev/null & terms="$terms $!"
	timeout 5 xdotool search --sync --onlyvisible --name "^$1\$" >/dev/null
	sleep 0.2
}
# dwm parks the windows of hidden tags left of the screen
shown() {
	for t in other base sub fresh; do
		id=$(xdotool search --name "^$t\$" 2>/dev/null) || continue
		eval "$(xdotool getwindowgeometry --shell "$id")"
		[ "$X" -lt 0 ] || printf '%s ' "$t"
	done
}
expect() {
	got=$(shown)
	[ "$got" = "$2 " ] || { echo "FAIL $1: expected '$2', got '$got'"; exit 1; }
	echo "ok   $1: $2"
}

key super+5;     open other
key super+2;     open base
key super+alt+2; open sub
key super+5

cp ./dwm "$tmp/dwm.new" && mv "$tmp/dwm.new" "$tmp/dwm"
kill -HUP $wm
xprop -root -f _DWM_WAKE 32c -set _DWM_WAKE 1
sleep 0.7
kill -0 $wm
expect "restart keeps the view" other

key super+2;     expect "Win+2 from another tag" base
key super+2;     expect "second Win+2" "base sub"
key super+2;     expect "third Win+2" sub
key super+2;     expect "fourth Win+2" base
key super+Tab;   expect "Win+Tab after the walk" other
key super+Tab;   expect "Win+Tab back" base
key super+alt+2; expect "Win+Alt+2" sub
key super+alt+2; expect "Win+Alt+2 again" sub
key super+2;     expect "Win+2 from the layer" base
key super+2;     open fresh
expect "window opened over both layers" "base sub fresh"
key super+2;     expect "it stays out of the layer" sub
key super+2;     expect "it belongs to the base tag" "base fresh"
key super+0;     expect "Win+0" "other base sub fresh"
key super+2;     expect "Win+2 from Win+0" "base fresh"
echo PASS
