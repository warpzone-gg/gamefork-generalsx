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

// WarpzoneSpectate.h /////////////////////////////////////////////////////////
// Warpzone: watching an online game (Warpzone room spectators).
//
// The launcher's Watch starts the game with --warpzone-join <room> and
// WARPZONE_SPECTATE=1; wz_handle_launch joins the room as a spectator (no seat,
// also while its match runs). The room host (the LAN game's host, WarpzoneNet)
// streams its own replay recording of the match to every spectator, from the
// start of the file, as it grows. The spectator writes it to WarpzoneLive<N>.rep
// in its user data folder and plays it as a live replay (RecorderClass live feed):
// the engine's replay viewer, every side visible, the logic waiting for the stream
// and catching up after a late join.
//
// Stream (peer channel 9, reliable, host -> spectator):
//   'N'                      a new match: the recording starts again
//   'D' <bytes>              the next bytes of the recording
//   'S' <frame u32> <size u32>  the first <size> bytes hold every command of the
//                            frames below <frame>
//   'E'                      the match is over, the recording is complete
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

namespace WarpzoneSpectate
{
	Bool requested();							///< WARPZONE_SPECTATE=1 (the launcher's Watch)
	void launched(void *client);				///< wz_handle_launch joined a room as a spectator
	Bool onEvent(void *client, const void *ev);	///< before WarpzoneNet; TRUE if handled
	void update(void *client);					///< every frame (host feed, spectator playback)
	Bool watching();
}
