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

// WarpzoneNet.h //////////////////////////////////////////////////////////////
// Warpzone: online play as a virtual LAN. In online mode every UDP socket of the
// game (LAN lobby, game transport) is a virtual socket: datagrams travel as
// Warpzone peer data, one Warpzone room per hosted game. The room host relays
// (rooms are a star), broadcasts go to everybody in the room. Each process gets
// a random virtual address 10.x.y.z; the lobby shows the rooms of this game by
// injecting each room's last game announcement (kept in the room's metadata),
// and sending anything to a room host's address joins that room. So the stock
// LAN lobby, game setup, lockstep network, archon and co-op work unchanged.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

struct sockaddr_in;

namespace WarpzoneNet
{
	// the libwarpzone client (wz_client *) and a function that polls it and hands
	// every event to onEvent(); set by WarpzoneServices
	void attach(void *client, void (*pump)());
	Bool available();				// a Warpzone client exists

	void setOnline(Bool on);		// the Online lobby was opened (TRUE) / the LAN lobby (FALSE)
	Bool online();
	UnsignedInt localIP();			// our virtual address (host order)
	Bool isBroadcast(UnsignedInt ip);

	// UDP hooks (virtual sockets)
	void bindPort(UnsignedShort port);
	void unbindPort(UnsignedShort port);
	Int write(UnsignedShort srcPort, const unsigned char *buf, UnsignedInt len, UnsignedInt ip, UnsignedShort port);
	Int read(UnsignedShort port, unsigned char *buf, UnsignedInt len, sockaddr_in *from);

	// LANAPI: called with its update; inGame = it has a current game (setup or match)
	void lanUpdate(Bool inGame, Bool amHost);
	void leaveRoom();

	// one libwarpzone event (const wz_event *); TRUE if it was ours
	Bool onEvent(const void *event);

	// the launcher started us into a room (--warpzone-join/--warpzone-code, wz_handle_launch
	// returned 1) or to its host screen (2): open the Online lobby by itself, join that game
	void launched(Int how);
	Bool takeOpenLobby();			// TRUE once: push the Online lobby now
	UnsignedInt autoJoinHost();		// the lobby joins the game of this host when it shows up (0: none)
	void autoJoinDone();

	// a line for the lobby's chat window ("" when nothing new)
	UnicodeString takeStatus();

	// ---- ranked (the Warpzone ladder: [[ladder]] 1v1 and 2v2 in the descriptor) ----
	// The Online lobby's RANKED buttons queue; the matchmaker makes a private room and the
	// library joins it. Its host (the server's pick) creates the LAN game on a map picked from
	// the match id, the others join it by themselves, the host starts once everybody is in,
	// every player reports the result from the score screen.
	Bool rankedAvailable();					// online, with a Warpzone client, not split screen
	void toggleRanked(const char *queue);	// enter that queue, or leave it when queued for it
	void leaveRankedQueue();
	const char *rankedQueue();				// the queue we wait in ("" none)
	Bool rankedMatch();						// in a ranked match (from match found to the result)
	Int rankedPlayers();					// humans in the match (2 or 4)
	/// host of a ranked match: TRUE once, create the LAN game now; seed picks the map
	Bool takeRankedCreate(UnsignedInt &seed);
	/// the team (0, 1) of a player by the name in its slot, -1 unknown
	Int rankedTeamOf(const UnicodeString &name);
	/// score screen of a LAN game: report a ranked match's result (no-op otherwise)
	void rankedFinished(Bool victory);
}
