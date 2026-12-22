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

// SplitScreen.h //////////////////////////////////////////////////////////////
// Warpzone: the split screen session (see Common/WarpzoneSplit.h for the layout and
// how the processes are started). Every player's process skips the intro and the
// shell map and goes straight to the LAN lobby; player 1 hosts a LAN game there and
// the others join it, again after every match. Player 1 picks map, armies and AI
// in the stock game setup and starts the match.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

namespace SplitScreen
{
	void applyGlobals();		///< after the command line: no intro / shell map, in-frame cursors
	void update();				///< every engine frame: main menu -> LAN lobby, rearm after a match
	void lanLobbyUpdate();		///< from the LAN lobby's update: host (player 1) or join player 1's game
	Int playersToStart();		///< SPLIT SCREEN: one per connected controller, at least 2 (CNC_SPLIT_PLAYERS overrides)
}
