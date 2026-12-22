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

// WarpzoneGameSwitch.h ///////////////////////////////////////////////////////
// Warpzone: one catalog entry for both games (2026-11-09: no second Generals
// entry; both games playable from the game's own menu). Zero Hour's main menu has a
// GENERALS button, the base game's a ZERO HOUR button. The engine quits with
// EXIT_GENERALS / EXIT_ZEROHOUR and the start program (packaging/linux/cnc-generals,
// packaging/windows/cnc-generals.c) starts the other game's engine. It sets
// CNC_SWITCH_GAME (= the other game) only when that game's files are there, and
// never in split screen. Header only: used by the menus and Main.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <stdlib.h>
#include "Common/WarpzoneVanilla.h"

namespace WarpzoneGameSwitch
{
	enum { EXIT_GENERALS = 110, EXIT_ZEROHOUR = 111 };

	/// the other game can be started from the main menu
	inline bool available()
	{
		const char *e = getenv( "CNC_SWITCH_GAME" );
		return e != nullptr && *e != 0 && !WarpzoneVanilla::active();
	}

	/// the exit code that makes the start program switch games (0 = none)
	inline int &requestedExit() { static int s_code = 0; return s_code; }
}
