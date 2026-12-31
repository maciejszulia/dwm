#!/bin/sh
# Checks frames, taskbar, snapping and the Windows keys on private Xvfb displays.
# usage: tests/win98.sh [part ...]     parts: mouse keys state monitors; default: all at once
#   DWM=path   binary to test, default ./dwm
set -eu
cd "$(dirname "$0")/.."
DWM=${DWM:-./dwm}

if [ $# -ne 1 ]; then
	[ $# -gt 0 ] || set -- mouse keys state monitors
	out=$(mktemp -d) pids='' bad=0 parts="$*"
	trap 'for p in $parts xclient; do rm -f "$out/$p"; done; rmdir "$out"' EXIT
	cc -o "$out/xclient" tests/xclient.c -lX11
	for part; do
		XCLIENT=$out/xclient sh "$0" "$part" >"$out/$part" 2>&1 & pids="$pids $!"
	done
	for pid in $pids; do wait "$pid" || bad=1; done
	for part; do echo "== $part"; cat "$out/$part"; done
	[ $bad = 1 ] || echo "ALL PASS"
	exit $bad
fi

part=$1
tmp=$(mktemp -d)
xvfb='' wm='' terms=''
cleanup() {
	kill $terms $wm $xvfb 2>/dev/null || :
	wait 2>/dev/null || :
	for f in bin/jgmenu_run bin/slock bin/pcmanfm display dwm log started twoscreens.so xclient; do
		rm -f "$tmp/$f"
	done
	rmdir "$tmp/bin" "$tmp"
}
trap cleanup EXIT
mkdir "$tmp/bin"
if [ -z "${XCLIENT:-}" ]; then
	XCLIENT=$tmp/xclient
	cc -o "$XCLIENT" tests/xclient.c -lX11
fi

W=1600 H=900
if [ "$part" = monitors ]; then # the second one stands to the right of the first
	set -- -screen 0 2600x${H}x24
else
	set -- -screen 0 ${W}x${H}x24
fi
Xvfb -displayfd 3 "$@" 3>"$tmp/display" 2>/dev/null &
xvfb=$!
n=0
until [ -s "$tmp/display" ]; do
	n=$((n + 1)); [ $n -lt 50 ] || { echo "Xvfb did not start"; exit 1; }
	sleep 0.1
done
DISPLAY=:$(cat "$tmp/display"); export DISPLAY
unset WINDOWID XAUTHORITY
if [ "$part" = monitors ]; then
	cc -shared -fPIC -o "$tmp/twoscreens.so" tests/twoscreens.c
	PRELOAD=$tmp/twoscreens.so
fi

# programs dwm starts leave a mark instead of running
for p in jgmenu_run slock pcmanfm; do
	printf '#!/bin/sh\necho %s >>"%s/started"\n' $p "$tmp" >"$tmp/bin/$p"
	chmod +x "$tmp/bin/$p"
done
cp "$DWM" "$tmp/dwm"
LD_PRELOAD="${PRELOAD:-}${LD_PRELOAD:+ $LD_PRELOAD}" PATH="$tmp/bin:$PATH" "$tmp/dwm" 2>"$tmp/log" &
wm=$!
sleep 0.4

fail() { echo "FAIL $*"; [ ! -s "$tmp/log" ] || head -40 "$tmp/log"; exit 1; }
alive() { kill -0 $wm 2>/dev/null || fail "$1: dwm died"; }
is() { alive "$1"; [ "$2" = "$3" ] || fail "$1: expected '$3', got '$2'"; echo "ok   $1"; }
# near NAME A B: equal within the 14 px a terminal rounds its size by
near() { alive "$1"; d=$(($2 - $3)); [ ${d#-} -le 14 ] || fail "$1: expected about $3, got $2"; echo "ok   $1"; }
key() { xdotool key "$@"; sleep 0.12; }
id() { xdotool search --name "^$1\$" 2>/dev/null | head -1; }
open() {
	st -g "${2:-80x24}" -T "$1" -e sleep 300 2>/dev/null & terms="$terms $!"
	timeout 5 xdotool search --sync --onlyvisible --name "^$1\$" >/dev/null
	sleep 0.15
}
# geometry of the client in X Y WIDTH HEIGHT, of its frame in FX FY FW FH
geo() {
	eval "$(xdotool getwindowgeometry --shell "$(id "$1")")"
	set -- $(xprop -id "$(id "$1")" -notype _NET_FRAME_EXTENTS | sed 's/.*= //; s/,//g')
	FB=$1 TOP=$3
	FX=$((X - FB)) FY=$((Y - TOP)) FW=$((WIDTH + 2 * FB)) FH=$((HEIGHT + TOP + FB))
}
focused() {
	w=$(xprop -root -notype _NET_ACTIVE_WINDOW | sed 's/.*# //; s/.*not found.*/none/')
	[ "$w" = none ] && echo none || xprop -id "$w" -notype WM_NAME | sed 's/.*= "//; s/"$//'
}
hidden() { geo "$1"; [ "$X" -lt 0 ] && echo yes || echo no; }
state() { xprop -id "$(id "$1")" -notype _NET_WM_STATE | sed 's/.*= *//; s/_NET_WM_STATE_//g'; }
# which window lies on top at a point
at() {
	eval "$(xdotool mousemove "$1" "$2" getmouselocation --shell)"
	xprop -id "$WINDOW" -notype WM_CLASS WM_NAME 2>/dev/null | sed -n 's/.*NAME = "\(.*\)"/\1/p; s/.*"dwm", "dwm"/bar/p'
}
drag() { # from x y to x y
	xdotool mousemove "$1" "$2" mousedown 1; sleep 0.05
	xdotool mousemove $((($1 + $3) / 2)) $((($2 + $4) / 2)); sleep 0.05
	xdotool mousemove "$3" "$4"; sleep 0.05
	xdotool mouseup 1; sleep 0.15
}
click() { xdotool mousemove "$1" "$2" click "${3:-1}"; sleep 0.15; }
# title bar buttons, counted from the right edge: 1 close, 2 maximize, 3 minimize
button() { geo "$1"; click $((FX + FW - FB - 11 - ($2 - 1) * 21)) $((FY + FB + 10)); }
restart() {
	kill -HUP $wm
	xprop -root -f _DWM_WAKE 32c -set _DWM_WAKE 1
	sleep 0.6
	alive restart
}

case $part in
mouse)
	open one; open two
	geo one; ox=$FX oy=$FY
	is "new windows cascade" "$(geo two; [ $FX -gt $ox ] && [ $FY -gt $oy ] && echo yes)" yes
	drag $((ox + 100)) $((oy + 12)) $((ox + 500)) $((oy + 312))
	geo one
	is "drag by the title: x" $FX $((ox + 400)); is "drag by the title: y" $FY $((oy + 300))
	is "a click on the frame focuses" "$(focused)" one
	xdotool mousemove $((ox + 60)) $((oy + 60)); sleep 0.1
	is "passing over a window does not focus it" "$(focused)" one

	geo one; w=$WIDTH x=$FX
	drag $((FX + FW - 2)) $((FY + 100)) $((FX + FW + 138)) $((FY + 100))
	geo one; near "right edge resizes" $WIDTH $((w + 140)); is "right edge keeps the left one" $FX $x
	r=$((FX + FW)) w=$WIDTH
	drag $((FX + 2)) $((FY + 100)) $((FX - 138)) $((FY + 100))
	geo one; near "left edge resizes" $WIDTH $((w + 140)); is "left edge keeps the right one" $((FX + FW)) $r
	b=$((FY + FH))
	drag $((FX + 2)) $((FY + 2)) $((FX + 62)) $((FY + 72))
	geo one; is "corner keeps the far corner" "$((FX + FW)) $((FY + FH))" "$r $b"

	geo one; g="$X $Y $WIDTH $HEIGHT"
	button one 2; geo one; is "maximize fills the width" $FW $W
	is "maximize sets the state" "$(state one)" "MAXIMIZED_VERT, MAXIMIZED_HORZ"
	button one 2; geo one; is "restore brings the geometry back" "$X $Y $WIDTH $HEIGHT" "$g"
	click $((FX + 80)) $((FY + 12)); click $((FX + 80)) $((FY + 12))
	geo one; is "double click maximizes" $FW $W
	drag 800 $((FY + 12)) 700 400
	geo one; is "tearing off a maximized window restores its size" "$WIDTH $HEIGHT" "${g#* * }"
	is "the torn off window stays under the pointer" "$([ $FX -lt 700 ] && [ $((FX + FW)) -gt 700 ] && echo yes)" yes

	drag $((FX + 60)) $((FY + 12)) 0 450
	geo one; is "left screen edge: half" "$FX $FW" "0 $((W / 2))"
	drag $((FX + 60)) $((FY + 12)) 600 300; geo one
	drag $((FX + 60)) $((FY + 12)) $((W - 1)) 450
	geo one; is "right screen edge: half" "$FX $FW" "$((W / 2)) $((W / 2))"
	drag $((FX + 60)) $((FY + 12)) 600 300; geo one
	drag $((FX + 60)) $((FY + 12)) 700 0
	geo one; is "top screen edge: whole screen" "$FX $FW" "0 $W"
	drag 800 $((FY + 12)) 600 300; geo one
	drag $((FX + 60)) $((FY + 12)) 0 10
	geo one; is "screen corner: quarter" "$FX $FW $([ $FH -lt 440 ] && echo yes)" "0 $((W / 2)) yes"
	drag $((FX + 60)) $((FY + 12)) 600 300

	button one 3; is "minimize hides" "$(hidden one)" yes
	is "minimize sets the state" "$(state one)" HIDDEN
	is "minimize passes the focus on" "$(focused)" two
	click 150 $((H - 12)); is "taskbar restores" "$(hidden one) $(focused)" "no one"
	click 150 $((H - 12)); is "taskbar minimizes the active window" "$(hidden one)" yes
	click 150 $((H - 12))
	click 370 $((H - 12)); is "taskbar switches" "$(focused)" two
	click 30 $((H - 12)); sleep 0.1; is "start button" "$(cat "$tmp/started")" jgmenu_run
	geo two; xdotool mousemove $((FX + FW - FB - 11)) $((FY + FB + 10)) mousedown 1; sleep 0.05
	xdotool mousemove 800 850 mouseup 1; sleep 0.15
	is "close button let go elsewhere does nothing" "$(hidden two)" no
	button two 1; is "close button closes" "$(id two)" ""
	open three; click 370 $((H - 12)) 2; is "middle click on the taskbar closes" "$(id three)" ""

	click $((W - 12)) $((H - 12)); is "desktop 9 by its number" "$(hidden one)" yes
	click $((W - 200)) $((H - 12)); is "desktop 1 by its number" "$(hidden one)" no
	click $((W - 12)) $((H - 12)) 3; is "right click sends the window there" "$(hidden one)" yes
	click 800 $((H - 12)) 4; is "wheel goes to the desktop before" "$(hidden one)" no
	;;
keys)
	open one; open two; open three
	key super; is "Win alone opens the start menu" "$(cat "$tmp/started")" jgmenu_run
	: >"$tmp/started"
	key super+2; key super+1; is "Win+digit is not Win alone" "$(cat "$tmp/started")" ""
	xdotool keydown super key 2 key 1 keyup super; sleep 0.15
	is "two digits under one Win" "$(cat "$tmp/started")$(hidden one)" no
	key super+e; key super+l; is "Win+E, Win+L" "$(tr '\n' ' ' <"$tmp/started")" "pcmanfm slock "

	is "focus before Alt+Tab" "$(focused)" three
	key alt+Tab; is "Alt+Tab" "$(focused)" two
	key alt+Tab; is "Alt+Tab swaps back" "$(focused)" three
	xdotool keydown alt; key Tab; key Tab; xdotool keyup alt; sleep 0.15
	is "Alt+Tab+Tab" "$(focused)" one
	xdotool keydown alt; key Tab; key Escape; xdotool keyup alt; sleep 0.15
	is "Escape leaves the focus" "$(focused)" one
	key alt+shift+Tab; is "Alt+Shift+Tab goes to the oldest" "$(focused)" two
	key super+Down; is "Win+Down minimizes" "$(hidden two) $(focused)" "yes one"
	xdotool keydown alt; key Tab; key Tab; key Tab; xdotool keyup alt; sleep 0.15
	is "Alt+Tab walks around" "$(focused)" one
	key super+d; key super+d; click 370 $((H - 12))
	is "a minimized window comes back" "$(hidden two) $(focused)" "no two"

	geo two; g="$X $Y $WIDTH $HEIGHT"
	key super+Left; geo two; is "Win+Left" "$FX $FW" "0 $((W / 2))"
	key super+Up; geo two; is "Win+Left, Win+Up: quarter" "$FX $FW $([ $FH -lt 440 ] && echo yes)" "0 $((W / 2)) yes"
	key super+Right; geo two; is "Win+Right from a quarter" "$FX" $((W / 2))
	key super+Down; geo two; is "Win+Down: half again" "$FX $([ $FH -gt 800 ] && echo yes)" "$((W / 2)) yes"
	key super+Left; geo two; is "Win+Left undoes Win+Right" "$X $Y $WIDTH $HEIGHT" "$g"
	key super+Up; geo two; is "Win+Up" "$FX $FW" "0 $W"
	key super+Down; geo two; is "Win+Down restores" "$X $Y $WIDTH $HEIGHT" "$g"

	key super+d; is "Win+D hides all" "$(hidden one)$(hidden two)$(hidden three)" yesyesyes
	key super+d; is "Win+D brings them back" "$(hidden one)$(hidden two)$(hidden three)" nonono
	key super+Down; b=$(for i in one two three; do hidden $i; done | tr -d '\n')
	key super+d; key super+d
	is "Win+D keeps what was minimized before" "$(for i in one two three; do hidden $i; done | tr -d '\n')" "$b"

	key super+ctrl+Right; is "Win+Ctrl+Right" "$(hidden one)" yes
	key super+ctrl+Left; is "Win+Ctrl+Left" "$(hidden one)" no
	key super+ctrl+d; open fresh; key super+1; key super+2
	is "Win+Ctrl+D is the first empty desktop" "$(hidden fresh)" no
	key alt+F4; is "Alt+F4" "$(id fresh)" ""
	key super+1

	geo one; g="$X $Y $WIDTH $HEIGHT"
	key super+t; geo one; is "Win+T tiles" "$([ "$g" != "$X $Y $WIDTH $HEIGHT" ] && echo yes)" yes
	key super+Left; a=$(focused); key super+Right
	is "Win+arrows change columns while tiled" "$([ "$a" != "$(focused)" ] && echo yes)" yes
	key super+f; geo one; is "Win+F brings the geometry back" "$X $Y $WIDTH $HEIGHT" "$g"
	;;
state)
	open one; open two 100x30; two=$(id two)
	"$XCLIENT" dialog "$two" ask & ask=$!; terms="$terms $ask"
	timeout 5 xdotool search --sync --onlyvisible --name '^ask$' >/dev/null; sleep 0.15
	geo two; cx=$((FX + FW / 2)); geo ask
	is "a dialog opens over its parent" "$([ $FX -lt $cx ] && [ $((FX + FW)) -gt $cx ] && echo yes)" yes
	dx=$((X + 150)) dy=$((Y + 60))
	geo two; click $((FX + 80)) $((FY + 12))
	is "it stays above a parent that was clicked" "$(focused) $(at $dx $dy)" "two ask"
	key super+Down; is "it goes away with its parent" "$(hidden two)$(hidden ask)" yesyes
	click 370 $((H - 12)); is "and comes back with it" "$(hidden two)$(hidden ask)" nono
	kill $ask; sleep 0.15

	geo two; g="$X $Y $WIDTH $HEIGHT"
	xdotool windowstate --add FULLSCREEN "$two"; sleep 0.15
	geo two; is "fullscreen has no frame" "$X $Y $WIDTH $HEIGHT $TOP" "0 0 $W $H 0"
	is "fullscreen covers the taskbar" "$(at 700 $((H - 5)))" two
	xdotool windowstate --remove FULLSCREEN "$two"; sleep 0.15
	geo two; is "leaving fullscreen" "$X $Y $WIDTH $HEIGHT" "$g"
	key super+Up; is "the taskbar is on top again" "$(at 700 $((H - 5)))" bar; key super+Down
	xdotool windowstate --add MAXIMIZED_VERT "$two"; sleep 0.15
	geo two; is "a client maximizes itself" $FW $W
	xdotool windowstate --remove MAXIMIZED_VERT "$two"; sleep 0.15
	geo two; is "and restores itself" "$X $Y $WIDTH $HEIGHT" "$g"
	xdotool windowminimize "$two"; sleep 0.15; is "a client minimizes itself" "$(hidden two)" yes
	click 370 $((H - 12))

	xdotool windowunmap "$two"; sleep 0.15; xdotool windowmap "$two"; sleep 0.2
	geo two; is "unmap and map, as okna-odtworz does" "$([ $X -ge 0 ] && [ $TOP -gt 10 ] && echo yes)" yes

	key super+Left; key super+3; open other; geo other; go="$X $Y $WIDTH $HEIGHT"; key super+1
	geo one; g1="$X $Y $WIDTH $HEIGHT"; geo two; g2="$X $Y $WIDTH $HEIGHT"
	click 150 $((H - 12)); [ "$(focused)" = one ] || click 370 $((H - 12))
	is "one has the focus" "$(focused)" one
	key super+Down; is "one is minimized before the restart" "$(hidden one)" yes
	restart
	is "a restart keeps it minimized" "$(hidden one)" yes
	geo two; is "a restart keeps the snapped window" "$X $Y $WIDTH $HEIGHT" "$g2"
	key super+3; geo other; is "a restart keeps a window of another desktop" "$X $Y $WIDTH $HEIGHT" "$go"
	key super+1; key alt+Tab
	geo one; is "and its geometry once restored" "$X $Y $WIDTH $HEIGHT" "$g1"
	restart; restart; geo one; is "two more restarts do not creep" "$X $Y $WIDTH $HEIGHT" "$g1"

	"$XCLIENT" dialog "$(id one)" own & terms="$terms $!"
	timeout 5 xdotool search --sync --onlyvisible --name '^own$' >/dev/null; sleep 0.15
	geo own; ox=$X
	drag $((X + 50)) $((Y + 50)) $((X + 150)) $((Y + 90))
	geo own; is "a client hands its title drag over" "$X" $((ox + 100))
	geo one; ox=$((X - 100))
	xdotool mousemove 1300 700; "$XCLIENT" drag "$(id one)"; sleep 0.1; xdotool mousemove 1200 600; sleep 0.1
	geo one; is "a late hand over does not stick to the pointer" "$X" $((ox + 100))
	;;
monitors)
	open one
	key super+shift+Right; geo one
	is "Win+Shift+Right: other monitor" "$([ $FX -ge $W ] && echo yes)" yes
	key super+Up; geo one; is "maximized there" "$FX $FW" "$W 1000"
	key super+shift+Left; geo one; is "still maximized on the first" "$FX $FW" "0 $W"
	key super+Down; geo one
	is "restored inside the first" "$([ $FX -ge 0 ] && [ $((FX + FW)) -le $W ] && echo yes)" yes
	xdotool keydown super; drag $((X + 60)) $((Y + 60)) $((W + 400)) 300; xdotool keyup super
	geo one; is "dragged to the other monitor" "$([ $((FX + FW / 2)) -ge $W ] && echo yes)" yes
	click $((W + 150)) 690; is "the second taskbar works" "$(hidden one)" yes
	click $((W + 150)) 690; is "and brings it back" "$(hidden one)" no
	restart; geo one; is "a restart keeps the monitor" "$([ $((FX + FW / 2)) -ge $W ] && echo yes)" yes
	;;
*) echo "unknown part: $part"; exit 2 ;;
esac
[ ! -s "$tmp/log" ] || { cat "$tmp/log"; exit 1; }
echo PASS
