/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// WarpzoneSplit.h ////////////////////////////////////////////////////////////
// Warpzone: local multiplayer on one machine as split screen. The engine has one
// player per process (one view, one control bar, one selection), so split screen is
// one game process per player, each a borderless window in its own tile of the
// screen, joined over the loopback LAN (CNC_INSTANCE=i: 127.0.0.i). The start
// program (packaging/linux/cnc-generals, packaging/windows/cnc-generals.c) starts
// them with CNC_SPLIT=i/N; the main menu's SPLIT SCREEN button asks it to by quitting
// with exit code EXIT_BASE + N (EXIT_BASE + 1: back to one screen).
// Header only: used by the window setup (Main, W3DDisplay), input and menus.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <stdio.h>
#include <stdlib.h>

namespace WarpzoneSplit
{
	enum { MAX_PLAYERS = 8, EXIT_BASE = 100 };

	inline void parse( int &index, int &count )
	{
		index = count = 0;
		const char *e = getenv( "CNC_SPLIT" );
		int i = 0, n = 0;
		if( e && sscanf( e, "%d/%d", &i, &n ) == 2 && n >= 2 && n <= MAX_PLAYERS && i >= 1 && i <= n )
		{
			index = i;
			count = n;
		}
	}

	/// this process's player (1..N), 0 = no split screen
	inline int index() { int i, n; parse( i, n ); return i; }
	/// players on this screen (2..8), 0 = no split screen
	inline int count() { int i, n; parse( i, n ); return n; }
	inline bool active() { return index() != 0; }
	/// player 1 hosts the LAN game and owns the session (closing it ends split screen)
	inline bool isHost() { return index() == 1; }

	/// this window (2..8) plays as its own Warpzone account, in that account's user data folder:
	/// its settings, stats and LAN preferences keep their plain names there (no _InstanceNN)
	inline bool &ownAccountDir() { static bool s_own = false; return s_own; }
	/// the per-instance file name suffix is only needed when several instances share one folder
	inline bool sharedUserDir( unsigned int instanceId ) { return instanceId > 1u && !ownAccountDir(); }

	/// the exit code that makes the start program restart with n players (1 = one screen)
	inline int &requestedPlayers() { static int s_n = 0; return s_n; }

	/** Tile of player `index` (1-based) of `count` in the work area (ax, ay, aw, ah):
		* the grid (columns x rows) that gives each player the biggest view, every view
		* clamped to an aspect between 4:3 and 16:9 and centred in its cell. */
	inline void tile( int index, int count, int ax, int ay, int aw, int ah, int &x, int &y, int &w, int &h )
	{
		int bestCols = 1, bestRows = count, bestW = 0, bestH = 0;
		for( int cols = 1; cols <= count; ++cols )
		{
			const int rows = (count + cols - 1) / cols;
			int cw = aw / cols, ch = ah / rows;
			// aspect clamp: 4:3 .. 16:9
			if( cw * 3 < ch * 4 ) ch = cw * 3 / 4;
			else if( cw * 9 > ch * 16 ) cw = ch * 16 / 9;
			if( cw * ch > bestW * bestH )
			{
				bestCols = cols; bestRows = rows; bestW = cw; bestH = ch;
			}
		}
		w = bestW & ~7;
		h = bestH & ~7;
		const int cellW = aw / bestCols, cellH = ah / bestRows;
		const int col = (index - 1) % bestCols, row = (index - 1) / bestCols;
		x = ax + col * cellW + (cellW - w) / 2;
		y = ay + row * cellH + (cellH - h) / 2;
	}
}
