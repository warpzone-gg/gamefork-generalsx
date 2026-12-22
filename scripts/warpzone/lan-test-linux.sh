#!/usr/bin/env bash
# LAN multiplayer on one machine, headless: several Zero Hour instances, each on
# its own Xvfb display (:94 + N - 1) with CNC_INSTANCE=N, so each has its own
# Options_InstanceNN.ini and LAN address 127.0.0.N (see LANInterfaceDevice::
# multiInstanceLoopbackIP). Uses build/linux64-deploy/GeneralsMD/GeneralsXZH in
# the unpacked package of the current VERSION (scratch/lan/install).
#   lan-test-linux.sh start N...      start instances
#   lan-test-linux.sh lobby N...      start them and click into the LAN lobby
#   lan-test-linux.sh match           instance 1 hosts, 2 joins, game starts
#   lan-test-linux.sh match3          the same with instance 3 as observer
#   lan-test-linux.sh archon          1 hosts, 2 joins, both "Archon 1" (one shared army),
#                                     slot 3 Easy Army, Alpine Assault (2 start spots)
#   lan-test-linux.sh coop            1 hosts, 2 joins, map "Co-op: USA 1" (campaign mission in co-op)
#   lan-test-linux.sh kill N          SIGKILL instance N (a dropped player); rejoin
#                                     with CNC_AUTO_REJOIN=1 lan-test-linux.sh lobby N
#   lan-test-linux.sh chat N text     in-game chat to everyone from instance N (Enter, text, Enter)
#   lan-test-linux.sh shot N name     screenshot of instance N -> scratch/lan/name.png
#   lan-test-linux.sh online N...     start them and click into the Online lobby (Warpzone rooms;
#                                     each instance needs a Warpzone account with a username in
#                                     scratch/lan/xdgN: XDG_DATA_HOME=... wz register <name>)
#   lan-test-linux.sh onlinematch     like match, over Warpzone (1 hosts a room, 2 joins it)
#   lan-test-linux.sh onlinematch3    the same with 3 players (LAN_WINE=3: the third on Windows)
#   lan-test-linux.sh stop            stop all instances and displays
# Click positions are for 1280x720 (main menu, LAN lobby, game options);
# LAN_W=960 (with LAN_H=540) runs smaller windows and scales the clicks
# (cheaper for the software renderer on a busy machine).
# LAN_ARGS<N>="--warpzone-join <room>" adds arguments for Linux instance N (the launcher's Join).
# LAN_WINE="2 ..." runs those instances as the Windows build under Wine (the zip of the
# current VERSION in scratch/lanwin, with build/win32's GeneralsXZH.exe; prefix
# .state/wineprefix): Linux and Windows clients in one LAN game.
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
version="$(head -1 VERSION)"
out=scratch/lan
disp() { echo ":$((93 + $1))"; }
W="${LAN_W:-1280}"; H="${LAN_H:-720}"
sx() { echo $(( $1 * W / 1280 )); }
sy() { echo $(( $1 * H / 720 )); }
click() { DISPLAY="$(disp "$1")" xdotool mousemove "$(sx "$2")" "$(sy "$3")" click 1; }
wheel() { DISPLAY="$(disp "$1")" xdotool mousemove "$(sx "$2")" "$(sy "$3")" click "$4"; }   # 4 up, 5 down

start() {
	mkdir -p "$out"
	if [ ! -d "$out/install/cnc-generals" ]; then
		mkdir -p "$out/install"
		tar -C "$out/install" -xzf "dist/$version/cnc-generals-$version-linux-x86_64.tar.gz"
	fi
	local bin=build/linux64-deploy/GeneralsMD/GeneralsXZH
	if [ -n "${CNC_GDB:-}" ]; then
		# CNC_GDB=N: instance N runs under gdb, backtrace in scratch/lan/gdbN.txt
		cp -f "$bin" "$out/install/cnc-generals/GeneralsXZH.real"
		printf '#!/bin/sh\nd="$(dirname "$0")"\n[ "$CNC_INSTANCE" = "%s" ] && exec gdb -batch -ex "handle SIGPIPE nostop noprint" -ex run -ex "bt 60" --args "$d/GeneralsXZH.real" "$@" > "%s/gdb%s.txt" 2>&1\nexec "$d/GeneralsXZH.real" "$@"\n' \
			"$CNC_GDB" "$root/$out" "$CNC_GDB" > "$out/install/cnc-generals/GeneralsXZH"
		chmod +x "$out/install/cnc-generals/GeneralsXZH"
	else
		cmp -s "$bin" "$out/install/cnc-generals/GeneralsXZH" || cp -f "$bin" "$out/install/cnc-generals/GeneralsXZH"
	fi
	local farm=scratch/zhdata zh="/data/steam/common/Command & Conquer Generals - Zero Hour"
	if [ ! -d "$farm" ]; then
		mkdir -p "$farm"
		for f in "$zh"/*; do ln -sfn "$f" "$farm/$(basename "$f")"; done
	fi
	for n in "$@"; do
		local d; d="$(disp "$n")"
		pgrep -f "Xvfb $d " >/dev/null || { Xvfb "$d" -screen 0 ${W}x${H}x24 -nolisten tcp >/dev/null 2>&1 & sleep 2; }
		mkdir -p "$out/xdg$n"
		if [[ " ${LAN_WINE:-} " == *" $n "* ]]; then
			if [ ! -d scratch/lanwin/cnc-generals ]; then
				mkdir -p scratch/lanwin && unzip -q -o "dist/$version/cnc-generals-$version-windows-x86.zip" -d scratch/lanwin
			fi
			cmp -s build/win32/GeneralsMD/GeneralsXZH.exe scratch/lanwin/cnc-generals/GeneralsXZH.exe || cp -f build/win32/GeneralsMD/GeneralsXZH.exe scratch/lanwin/cnc-generals/
			env DISPLAY="$d" WINEPREFIX="$root/.state/wineprefix" WINEDEBUG=-all CNC_NO_REPORT=1 CNC_INSTANCE="$n" CNC_FRAME_LOG=1 ${CNC_AUTO_REJOIN:+CNC_AUTO_REJOIN=1} \
				CNC_GENERALS_ZH_PATH="Z:$root/$farm" WINEPATH="Z:$root/$farm" \
				setsid sh -c 'cd "$1" && shift && exec "$@"' sh "$root/$farm" "$root/.toolchain/wine/bin/wine" "$root/scratch/lanwin/cnc-generals/GeneralsXZH.exe" -useCwd -win -xres $W -yres $H \
				>"$out/g$n.out" 2>&1 &
			echo "instance $n on $d (Windows build under Wine)"
			continue
		fi
		env DISPLAY="$d" XDG_DATA_HOME="$root/$out/xdg$n" CNC_NO_REPORT=1 CNC_INSTANCE="$n" CNC_FRAME_LOG=1 LP_NUM_THREADS="${LP_NUM_THREADS:-2}" ${CNC_AUTO_REJOIN:+CNC_AUTO_REJOIN=1} \
			VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json SDL_AUDIO_DRIVER=dummy \
			setsid "$out/install/cnc-generals/cnc-generals" --data "$root/$farm" -win -xres $W -yres $H $(eval echo "\${LAN_ARGS$n:-}") \
			>"$out/g$n.out" 2>&1 &
		echo "instance $n on $d"
	done
}

case "${1:-}" in
start) shift; start "$@" ;;
lobby)
	shift; start "$@"; sleep 25
	for _ in 1 2 3; do for n in "$@"; do DISPLAY="$(disp "$n")" xdotool key Escape; done; sleep 8; done
	sleep 4
	for n in "$@"; do click "$n" 1030 208; done; sleep 4   # MULTIPLAYER
	for n in "$@"; do click "$n" 1030 "${LOBBY_Y:-208}"; done; sleep 6   # NETWORK (ONLINE: 160)
	;;
online) shift; LOBBY_Y=160 "$0" lobby "$@" ;;
onlinematch3)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	"$0" online 1 2 3
	click 1 222 629; sleep 20                    # CREATE GAME (hosts a Warpzone room)
	click 1 215 222; sleep 2; click 1 128 250; sleep 3   # slot 3: Open
	for n in 2 3; do click "$n" 500 171; sleep 1; click "$n" 500 629; sleep 15; done   # JOIN GAME
	click 2 261 640; sleep 2; click 3 261 640; sleep 3   # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
onlinematch)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	"$0" online 1 2
	click 1 222 629; sleep 20                    # CREATE GAME (hosts a Warpzone room)
	click 2 500 171; sleep 1; click 2 500 629; sleep 15  # select the online game, JOIN GAME
	click 2 261 640; sleep 3                     # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
match)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	rm -f "$out"/xdg*/GeneralsX/GeneralsZH/WarpzoneRejoin.txt "$out"/xdg*/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt .state/wineprefix/drive_c/users/*/AppData/Roaming/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt
	"$0" lobby 1 2
	click 1 222 629; sleep 6                     # CREATE GAME
	click 2 500 171; sleep 1; click 2 500 629; sleep 6  # select game, JOIN GAME
	click 2 261 640; sleep 3                     # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
match3)
	# like match, plus instance 3 joins as an observer (sees every player's money and units)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	rm -f "$out"/xdg*/GeneralsX/GeneralsZH/WarpzoneRejoin.txt "$out"/xdg*/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt .state/wineprefix/drive_c/users/*/AppData/Roaming/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt
	"$0" lobby 1 2 3
	click 1 222 629; sleep 6                     # CREATE GAME
	click 1 215 222; sleep 2; click 1 128 250; sleep 2   # slot 3: Open
	for n in 2 3; do click "$n" 500 171; sleep 1; click "$n" 500 629; sleep 6; done
	click 3 620 222; sleep 2                     # slot 3 army list
	for _ in 1 2 3 4 5 6 7 8 9 10 11 12; do wheel 3 620 300 5; done
	sleep 1; click 3 515 337; sleep 2            # Observer
	click 2 261 640; sleep 2; click 3 261 640; sleep 3   # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
archon)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	rm -f "$out"/xdg*/GeneralsX/GeneralsZH/WarpzoneRejoin.txt "$out"/xdg*/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt .state/wineprefix/drive_c/users/*/AppData/Roaming/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt
	"$0" lobby 1 2
	click 1 222 629; sleep 6                     # CREATE GAME
	click 2 500 171; sleep 1; click 2 500 629; sleep 6  # select game, JOIN GAME
	for n in 1 2; do                             # team list -> Archon 1
		y=$((137 + 28 * n))
		click "$n" 850 "$y"; sleep 2
		for _ in 1 2 3; do wheel "$n" 840 $((y + 75)) 5; done
		sleep 1; click "$n" 837 $((y + 71)); sleep 3
	done
	click 1 215 222; sleep 2; click 1 150 294; sleep 3   # slot 3: Easy Army
	click 2 261 640; sleep 3                     # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
coop)
	pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 2
	rm -f "$out"/xdg*/GeneralsX/GeneralsZH/WarpzoneRejoin.txt "$out"/xdg*/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt .state/wineprefix/drive_c/users/*/AppData/Roaming/warpzone/saves/*/command-conquer-generals/WarpzoneRejoin.txt
	"$0" lobby 1 2
	click 1 222 629; sleep 6                     # CREATE GAME
	click 2 500 171; sleep 1; click 2 500 629; sleep 6  # select game, JOIN GAME
	click 1 1055 364; sleep 4                    # SELECT MAP
	for _ in $(seq 1 80); do wheel 1 600 300 5; done
	for _ in 1 2 3 4 5 6 7; do wheel 1 600 300 4; done
	sleep 1; click 1 410 204; sleep 2; click 1 1060 316; sleep 4   # Co-op: USA 1, ACCEPT
	click 2 261 640; sleep 3                     # ACCEPT
	click 1 261 640                              # PLAY GAME
	;;
kill)
	for p in $(pgrep -x GeneralsXZH); do
		grep -qz "CNC_INSTANCE=$2" "/proc/$p/environ" 2>/dev/null && kill -9 "$p" && echo "killed instance $2 ($p)"
	done
	;;
chat)
	DISPLAY="$(disp "$2")" xdotool key Return; sleep 2
	DISPLAY="$(disp "$2")" xdotool type --delay 150 "$3"; sleep 1
	DISPLAY="$(disp "$2")" xdotool key Return ;;
shot) ffmpeg -loglevel error -y -f x11grab -video_size ${W}x${H} -i "$(disp "$2")" -frames:v 1 "$out/$3.png" ;;
stop) pkill -9 -x GeneralsXZH; pkill -9 -f "GeneralsXZH[.]real"; pkill -9 -f "GeneralsXZH[.]exe"; sleep 1; pkill -f "Xvfb :9[4-9] "; true ;;
*) sed -n '2,16p' "$0"; exit 1 ;;
esac
