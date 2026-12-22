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

// WarpzoneRejoin.h ///////////////////////////////////////////////////////////
// Warpzone: rejoining a running LAN game.
//
// A player who dropped out (the AI took over their side, see Player::takeOverByAI)
// starts the game again and gets asked in the LAN lobby whether to rejoin. Then:
//  1. The client connects (TCP, port WZ_REJOIN_PORT) to the packet router of the
//     running game and asks for its slot.
//  2. The router sends MSG_WZ_PLAYER_REJOIN(slot, ip) through the lockstep. On the
//     frame E it executes, every client hands the side back from the AI and
//     re-adds the player's connection; the rejoiner's frames E+1 .. J-1 are empty.
//  3. When the router has executed frame J-1, it sends its replay recording (all
//     commands of the game so far) and the network state (run ahead, router,
//     connected players).
//  4. The rejoiner starts the game from the replay header's game setup and
//     simulates the recorded frames 0 .. J-1 as fast as it can, keeping its
//     connections alive, then plays frame J live. The others wait for it at J.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

class GameInfo;

enum { WZ_REJOIN_PORT = 8089 };
enum { WZ_REJOIN_MARGIN_FRAMES = 10 };			///< frames after run ahead before the rejoiner plays live
enum { WZ_REJOIN_GRACE_MS = 5 * 60 * 1000 };	///< time the others wait for the rejoiner to load and catch up

/// What the rejoiner needs to start its network (sent by the packet router).
struct RejoinCatchUp
{
	AsciiString logPath;					///< the router's recording of the game up to endFrame-1
	UnsignedInt endFrame;					///< first frame played live
	Int runAhead;
	Int frameRate;
	Int packetRouterSlot;
	UnsignedInt connectedMask;		///< slots still in the game (rejoiner included)
	Int localSlot;
	AsciiString gameOptions;			///< game setup from the recording's header
};

namespace WarpzoneRejoin
{
	// ---- running game (every client listens, the packet router serves) ----
	void serviceUpdate();																			///< call every network update while in a LAN game
	void onRejoinScheduled(Int slot, UnsignedInt endFrame);		///< MSG_WZ_PLAYER_REJOIN executed
	void serviceShutdown();

	// ---- rejoin ticket: written when a LAN game starts, used after a crash/drop ----
	void writeTicket(const GameInfo *game, Int localSlot);
	void deleteTicket();
	Bool hasTicket(UnicodeString *gameName = nullptr);

	// ---- rejoiner ----
	enum ClientState { CLIENT_IDLE, CLIENT_BUSY, CLIENT_DONE, CLIENT_FAILED };
	Bool clientStart(UnsignedInt localIP);										///< from the ticket; FALSE if there is none
	ClientState clientUpdate();																///< call every frame while busy
	const RejoinCatchUp &clientResult();
	UnicodeString clientError();
	void clientReset();
}
