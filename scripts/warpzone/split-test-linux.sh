#!/usr/bin/env bash
# Split screen on one machine, headless: one Xvfb display (:90, SPLIT_W x SPLIT_H, default
# 1920x1080) and the start script of the current VERSION's package with the fresh
# build/linux64-deploy binary and packaging/linux/cnc-generals (scratch/split/install).
#   split-test-linux.sh start N     start script with --split N (players auto-host / auto-join)
#   split-test-linux.sh single      start script without --split (main menu: SPLIT SCREEN button;
#                                   CNC_SPLIT_PLAYERS=N picks the number the button starts)
#   split-test-linux.sh shot name   screenshot of the whole display -> scratch/split/name.png
#   split-test-linux.sh stop        stop the game processes and the display
# Logs: scratch/split/xdg/cnc-generals/logs (player N: *-pN.log). SPLIT_ENV="A=1 B=2" adds
# environment (e.g. CNC_PAD_SCRIPT: every player process gets the same scripted pad).
# Note: never pkill -f a pattern that this shell's own command line contains.
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
version="$(head -1 VERSION)"
out=scratch/split
W="${SPLIT_W:-1920}"; H="${SPLIT_H:-1080}"
prepare() {
	mkdir -p "$out/xdg"
	if [ ! -d "$out/install/cnc-generals" ]; then
		mkdir -p "$out/install"
		tar -C "$out/install" -xzf "dist/$version/cnc-generals-$version-linux-x86_64.tar.gz"
	fi
	cmp -s build/linux64-deploy/GeneralsMD/GeneralsXZH "$out/install/cnc-generals/GeneralsXZH" || cp -f build/linux64-deploy/GeneralsMD/GeneralsXZH "$out/install/cnc-generals/"
	cp -f packaging/linux/cnc-generals "$out/install/cnc-generals/cnc-generals"
	local farm=scratch/zhdata zh="/data/steam/common/Command & Conquer Generals - Zero Hour"
	if [ ! -d "$farm" ]; then
		mkdir -p "$farm"
		for f in "$zh"/*; do ln -sfn "$f" "$farm/$(basename "$f")"; done
	fi
	pgrep -f "^Xvfb :90 " >/dev/null || { setsid Xvfb :90 -screen 0 "${W}x${H}x24" -nolisten tcp >/dev/null 2>&1 & sleep 2; }
}
run() {
	prepare
	# shellcheck disable=SC2086
	env DISPLAY=:90 XDG_DATA_HOME="$root/$out/xdg" CNC_NO_REPORT=1 LP_NUM_THREADS="${LP_NUM_THREADS:-2}" \
		VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json SDL_AUDIO_DRIVER=dummy ${SPLIT_ENV:-} \
		setsid "$out/install/cnc-generals/cnc-generals" --data "$root/scratch/zhdata" "$@" > "$out/wrapper.out" 2>&1 &
}
case "${1:-}" in
start) run --split "${2:-2}" ;;
single) run -win -xres 1280 -yres 720 ;;
shot) ffmpeg -loglevel error -y -f x11grab -draw_mouse 0 -video_size "${W}x${H}" -i :90 -frames:v 1 "$out/$2.png" ;;
stop) pkill -x GeneralsXZH; sleep 2; pkill -f "^Xvfb :90 "; true ;;
*) sed -n '2,13p' "$0"; exit 1 ;;
esac
