#!/usr/bin/env bash
# Headless test of the packaged Linux build: unpacks it into scratch/, starts
# Zero Hour on Xvfb with Mesa's software Vulkan (lavapipe), takes screenshots
# and stops the game again (by PID). Game files: a symlink farm of the Steam
# folder in scratch/zhdata, so nothing new is ever written there.
#   scripts/warpzone/smoke-linux.sh [seconds=60] [display=:93]
# SMOKE_KEYS="20:Escape 30:Escape" sends key presses (xdotool) at those seconds;
# SMOKE_CLICKS="40:640,360" clicks there, SMOKE_DRAGS="50:x1,y1-x2,y2" drags with the left button. SMOKE_ARGS: more arguments for the game
# (e.g. --warpzone-warp); SMOKE_XDG: its XDG_DATA_HOME (default scratch/xdg; the
# Warpzone home and the account saves are in there), so two folders act as two machines.
# SMOKE_RES=2400x1080 runs at another size (e.g. a phone's 20:9; clicks are in that size). SMOKE_SETUP: see below. SMOKE_QUIT=<second> closes the game politely then (as the window's close button does).
# SMOKE_AUDIO=1 routes the game's sound through ALSA's file plugin into audio-meter.py:
# scratch/shots/audio.log gets one line per second (nz=0.000 = silence). A Wine run takes
# the same ALSA_CONFIG_PATH (see docs/STATUS.md, hardware verification).
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
secs="${1:-60}"; disp="${2:-:93}"
res="${SMOKE_RES:-1280x720}"
version="$(head -1 VERSION)"
zh="/data/steam/common/Command & Conquer Generals - Zero Hour"
farm=scratch/zhdata
game=zh; bin=GeneralsXZH
# SMOKE_GAME=generals: the base game (its Steam folder, farm scratch/gdata)
if [ "${SMOKE_GAME:-zh}" = generals ]; then
	zh="/data/steam/common/Command and Conquer Generals"; farm=scratch/gdata; game=generals; bin=GeneralsX
fi
# SMOKE_DATA: another prepared game folder instead of the farm (e.g. scratch/tabletfarm)
[ -z "${SMOKE_DATA:-}" ] || farm="$SMOKE_DATA"
if [ ! -d "$farm" ]; then
	mkdir -p "$farm"
	for f in "$zh"/*; do ln -sfn "$f" "$farm/$(basename "$f")"; done
fi
xdg="${SMOKE_XDG:-$root/scratch/xdg}"
rm -rf scratch/install && mkdir -p scratch/install "$xdg" scratch/shots
tar -C scratch/install -xzf "dist/$version/cnc-generals-$version-linux-x86_64.tar.gz"
# SMOKE_SETUP: a shell command run in scratch/install/cnc-generals after unpacking (e.g. swap a library)
[ -z "${SMOKE_SETUP:-}" ] || (cd scratch/install/cnc-generals && eval "$SMOKE_SETUP")
audio_env=()
if [ -n "${SMOKE_AUDIO:-}" ]; then
	printf 'pcm.!default {\n type file\n slave.pcm "null"\n file "|python3 -I %s/scripts/warpzone/audio-meter.py 384000 %s/scratch/shots/audio.log"\n format "raw"\n}\n' "$root" "$root" > scratch/shots/asound.conf
	audio_env=(ALSA_CONFIG_PATH="/usr/share/alsa/alsa.conf:$root/scratch/shots/asound.conf")
fi
Xvfb "$disp" -screen 0 ${res}x24 -nolisten tcp >/dev/null 2>&1 &
xpid=$!
trap 'kill $gpid $xpid 2>/dev/null || true' EXIT
sleep 2
env "${audio_env[@]}" DISPLAY="$disp" XDG_DATA_HOME="$xdg" CNC_NO_REPORT=1 \
	VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json \
	SDL_AUDIO_DRIVER="${SDL_AUDIO_DRIVER:-dummy}" \
	scratch/install/cnc-generals/cnc-generals --game $game --data "$root/$farm" -win -xres ${res%x*} -yres ${res#*x} ${SMOKE_ARGS:-} &
gpid=$!
for t in $(seq 10 10 "$secs"); do
	sleep 10
	kill -0 $gpid 2>/dev/null || { echo "game exited after ~${t}s"; break; }
	for k in ${SMOKE_KEYS:-}; do [ "${k%%:*}" = "$t" ] && DISPLAY="$disp" xdotool key "${k#*:}"; done
	for c in ${SMOKE_CLICKS:-}; do [ "${c%%:*}" = "$t" ] && { xy="${c#*:}"; DISPLAY="$disp" xdotool mousemove "${xy%,*}" "${xy#*,}" click 1; }; done
	# SMOKE_WHEEL="50:-20": that many wheel steps at the screen centre (negative: zoom out)
	for c in ${SMOKE_WHEEL:-}; do [ "${c%%:*}" = "$t" ] && { n="${c#*:}"; b=4; [ "$n" -lt 0 ] && { b=5; n=$(( -n )); }
		DISPLAY="$disp" xdotool mousemove $(( ${res%x*} / 2 )) $(( ${res#*x} / 3 )); for k in $(seq 1 "$n"); do DISPLAY="$disp" xdotool click $b; sleep 0.05; done; }; done
	# SMOKE_DRAGS="50:x1,y1-x2,y2": left-button drag from x1,y1 to x2,y2 at that second
	for c in ${SMOKE_DRAGS:-}; do [ "${c%%:*}" = "$t" ] && { a="${c#*:}"; f="${a%-*}"; e="${a#*-}"
		DISPLAY="$disp" xdotool mousemove "${f%,*}" "${f#*,}" mousedown 1; sleep 0.3
		for k in 1 2 3 4 5 6 7 8; do DISPLAY="$disp" xdotool mousemove $(( ${f%,*} + (${e%,*} - ${f%,*}) * k / 8 )) $(( ${f#*,} + (${e#*,} - ${f#*,}) * k / 8 )); sleep 0.1; done
		DISPLAY="$disp" xdotool mouseup 1; }; done
	if [ "${SMOKE_QUIT:-}" = "$t" ]; then
		# a polite quit, like closing the window (SDL turns SIGINT into its quit event)
		pkill -INT -f "scratch/install/cnc-generals/$bin" || true
		for i in $(seq 1 30); do pgrep -f "scratch/install/cnc-generals/$bin" >/dev/null || break; sleep 1; done
		echo "quit requested at ${t}s"
		break
	fi
	[ -n "${SMOKE_KEYS:-}${SMOKE_CLICKS:-}${SMOKE_DRAGS:-}${SMOKE_WHEEL:-}" ] && sleep 3
	ffmpeg -loglevel error -y -f x11grab -video_size $res -i "$disp" -frames:v 1 "scratch/shots/$game-$t.png" || true
done
if [ -n "${SMOKE_AUDIO:-}" ]; then
	sleep 1; pkill -f "[a]udio-meter.py" || true
	echo "audio: $(grep -vc 'nz=0.000 f32peak=0.000' scratch/shots/audio.log || true) of $(wc -l < scratch/shots/audio.log) seconds with sound"
fi
log="$(ls -t "$xdg"/cnc-generals/logs/*.log | head -1)"
echo "log: $log"; tail -15 "$log"
