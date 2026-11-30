#!/usr/bin/env bash
# Text input and clipboard on Wayland (N8.9). Runs the text example under a
# headless sway; glim-wayland-input-probe clicks with a virtual pointer and
# types as the input method through text-input-v3. The clipboard round-trips
# through Glim's edit menu and PC key chords (wtype); the primary selection
# through selections and a middle click.
#
#   tools/wayland-text-e2e.sh
#
# Needs sway, wtype and wl-clipboard. Env: GLIM_BUILD_DIR.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=${GLIM_BUILD_DIR:-$root/build/linux-vulkan-debug}
app=$build/examples/text/glim-text
probe=$build/packages/glim-shell-wayland/glim-wayland-input-probe
[ -x "$app" ] && [ -x "$probe" ] || { echo "FAIL: build glim-text and glim-wayland-input-probe in $build"; exit 1; }

tmp=$(mktemp -d)
export XDG_RUNTIME_DIR=$tmp
chmod 700 "$tmp"
pids=()
app_pid=0
cleanup() {
  for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done
  rm -rf "$tmp"
}
trap cleanup EXIT
fail() {
  echo "FAIL: $1"
  kill -0 "$app_pid" 2>/dev/null && echo "app alive" || echo "app exited"
  SWAYSOCK=$(ls "$tmp"/sway-ipc.*.sock 2>/dev/null | head -1) || true
  export SWAYSOCK
  swaymsg -t get_tree 2>&1 | grep -E '"(name|app_id|focused|rect)"' | head -20 || true
  swaymsg -t get_seats 2>&1 | head -20 || true
  echo "--- app protocol"
  grep -E 'wl_pointer|wl_keyboard|zwp_text_input|xdg_toplevel.configure|wl_seat.capabilities' "$tmp/wl.log" 2>/dev/null | tail -40 || true
  for log in sway ime app; do
    echo "--- $log"
    tail -40 "$tmp/$log.log" 2>/dev/null || true
  done
  exit 1
}
# until <file> <fixed string> <what>: up to 20 s.
until_log() {
  for _ in $(seq 100); do
    grep -qxF -- "$2" "$tmp/$1.log" 2>/dev/null && return
    sleep 0.2
  done
  fail "never $3"
}
# until_last <file> <prefix> <line> <what>: the latest line starting with
# prefix becomes line, up to 20 s.
until_last() {
  for _ in $(seq 100); do
    [ "$(grep -- "^$2" "$tmp/$1.log" 2>/dev/null | tail -1)" = "$3" ] && return
    sleep 0.2
  done
  fail "never $4; last: $(grep -- "^$2" "$tmp/$1.log" 2>/dev/null | tail -1)"
}
field() { until_last app 'text value' "text value $1" "$2"; }
# The field's text and selection as the input method sees them (bytes).
selection() {
  until_last ime 'ime state' "ime state active=1 purpose=0 hint=0 cursor=$1 anchor=$2 surrounding=$3" "$4"
}
# until_paste <expected> <what> [--primary]: another client reads expected.
until_paste() {
  for _ in $(seq 50); do
    [ "$(wl-paste -n ${3:-} 2>/dev/null)" = "$1" ] && return
    sleep 0.2
  done
  fail "never $2; another client read '$(wl-paste -n ${3:-} 2>&1)'"
}

cat > "$tmp/sway.conf" <<'EOF'
default_border none
output HEADLESS-1 resolution 800x600 position 0 0
EOF
WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 \
  sway -c "$tmp/sway.conf" > "$tmp/sway.log" 2>&1 &
pids+=($!)
for _ in $(seq 50); do
  socket=$(cd "$tmp" && ls wayland-[0-9] 2>/dev/null | head -1) && [ -n "$socket" ] && break
  sleep 0.2
done
[ -n "${socket:-}" ] || fail "sway never opened a Wayland socket"
export WAYLAND_DISPLAY=$socket

mkfifo "$tmp/ime.in"
"$probe" < "$tmp/ime.in" > "$tmp/ime.log" 2>&1 &
pids+=($!)
exec 3> "$tmp/ime.in"
for _ in $(seq 50); do grep -q '^input ready$' "$tmp/ime.log" && break; sleep 0.2; done
grep -q '^input ready$' "$tmp/ime.log" || fail "the input probe never bound"

WAYLAND_DEBUG=client "$app" > "$tmp/app.log" 2> "$tmp/wl.log" &
app_pid=$!
pids+=("$app_pid")

click() { echo "click $1 $2 $3" >&3; }

# The field sits at the window's top left, and the window fills the output.
# Click until the field takes focus and the input method activates on it,
# with an empty normal (not password) text.
for _ in $(seq 30); do
  click 40 16 left
  sleep 0.5
  grep -qxF 'ime state active=1 purpose=0 hint=0 cursor=0 anchor=0 surrounding=' "$tmp/ime.log" && break
done
until_log ime 'ime state active=1 purpose=0 hint=0 cursor=0 anchor=0 surrounding=' "activated the input method"

# A keyboard attaching sends keymap and repeat_info; the app takes both.
wtype -k F13
sleep 0.5
kill -0 "$app_pid" 2>/dev/null || fail "the app exited when a keyboard attached"

# Composition shows in the field, the commit replaces it, and the shell
# reports the new text and caret back as surrounding text (bytes).
echo 'preedit にほん' >&3
until_log app 'text value にほん' "showed the composition"
echo 'commit 日本' >&3
until_log app 'text value 日本' "committed the composition"
until_log ime 'ime state active=1 purpose=0 hint=0 cursor=6 anchor=6 surrounding=日本' "sent the surrounding text"
echo 'delete 3 0' >&3
until_log app 'text value 日' "deleted surrounding text"

# Clipboard out: on a field holding text with no selection, the edit menu
# offers Select All first; then Cut is first. The cut text reaches other
# clients.
click 60 16 right
sleep 0.5
click 78 30 left
sleep 0.5
click 60 16 right
sleep 0.5
click 78 30 left
until_log app 'text value ' "cut from the edit menu"
[ "$(wl-paste -n)" = 日 ] || fail "another client read '$(wl-paste -n 2>&1)', not the cut text"

# Clipboard in: text copied by another client is the empty field's only
# menu item, Paste.
wl-copy outside
sleep 0.5
click 60 16 right
sleep 0.5
click 78 30 left
until_log app 'text value outside' "pasted from another client"
selection 7 7 outside "placed the caret after the paste"

# wtype's keyboard left with it. A keyboard that stays keeps the seat's
# keyboard while each wtype attaches its own; the app takes the new one.
echo keyboard >&3
sleep 0.5

# Key chords (xkb keymap and modifiers): select all reaches other clients
# as the primary selection; copy as the clipboard.
wl-copy before
wtype -M ctrl a -m ctrl
selection 7 0 outside "selected all with Ctrl+A"
until_paste outside "offered the selection as the primary selection" --primary
wtype -M ctrl c -m ctrl
until_paste outside "copied with Ctrl+C"

# Line and word moves; Shift extends; cut, paste, undo and redo.
wtype -k Home
selection 0 0 outside "moved to the line start with Home"
wtype -M shift -k End -m shift
selection 7 0 outside "selected to the line end with Shift+End"
wl-copy before
wtype -M ctrl x -m ctrl
field '' "cut with Ctrl+X"
until_paste outside "cut to the clipboard with Ctrl+X"
wtype -M ctrl v -m ctrl
field outside "pasted with Ctrl+V"
wtype -M ctrl z -m ctrl
field '' "undid the paste with Ctrl+Z"
wtype -M ctrl -M shift z -m shift -m ctrl
field outside "redid the paste with Ctrl+Shift+Z"
wtype -k Left
selection 6 6 outside "moved left with Left"
wtype -M ctrl -k Left -m ctrl
selection 0 0 outside "moved a word left with Ctrl+Left"

# Middle click: the caret goes to the click (past the text's end), and
# another client's primary selection is inserted there.
printf zz | wl-copy --primary
sleep 0.5
click 300 16 middle
field outsidezz "pasted the primary selection at a middle click"

# Closing the window ends the app normally.
SWAYSOCK=$(ls "$tmp"/sway-ipc.*.sock | head -1) swaymsg kill > /dev/null
for _ in $(seq 50); do kill -0 "$app_pid" 2>/dev/null || break; sleep 0.2; done
kill -0 "$app_pid" 2>/dev/null && fail "the app did not exit when its window closed"
wait "$app_pid" || fail "the app exited with $? when its window closed"

echo "wayland text: composed 日本, deleted to 日, cut to and pasted from other clients; key chords select, move, cut, copy, paste, undo and redo; primary selection offered and pasted by middle click"
