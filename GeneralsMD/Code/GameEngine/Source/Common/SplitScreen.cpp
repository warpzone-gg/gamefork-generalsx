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

// SplitScreen.cpp: Warpzone split screen session, see SplitScreen.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/SplitScreen.h"
#include "Common/WarpzoneSplit.h"
#include "Common/GlobalData.h"
#include "GameClient/Gamepad.h"
#include "GameClient/Shell.h"
#include "GameClient/MapUtil.h"
#include "Common/UserPreferences.h"
#include "Common/QuotedPrintable.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/WarpzoneNet.h"

namespace SplitScreen
{

static Bool s_wantLobby = TRUE;		// push the LAN lobby from the main menu
static Bool s_wantGame = TRUE;		// in the lobby: host (player 1) / join player 1's game
static Bool s_wasInGame = FALSE;
static UnsignedInt s_lobbyFrames = 0;

void applyGlobals()
{
	if (!WarpzoneSplit::active())
		return;
	TheWritableGlobalData->m_playIntro = FALSE;
	TheWritableGlobalData->m_playSizzle = FALSE;
	TheWritableGlobalData->m_shellMapOn = FALSE;	// N shell maps behind the menus would cost every window frames
	fprintf(stderr, "Warpzone: split screen: player %d of %d\n", WarpzoneSplit::index(), WarpzoneSplit::count());
}

void update()
{
	if (!WarpzoneSplit::active() || !TheShell || !TheGameLogic)
		return;
	const Bool inGame = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if (s_wasInGame && !inGame)
	{
		s_wantGame = TRUE;	// a match ended: the lobby hosts / joins again
		s_lobbyFrames = 0;
	}
	s_wasInGame = inGame;

	if (s_wantLobby && TheShell->isShellActive() && !inGame && TheShell->getScreenCount() == 1 && TheShell->isAnimFinished()
		&& TheShell->top() != nullptr && TheShell->top()->getFilename().endsWithNoCase("MainMenu.wnd"))
	{
		s_wantLobby = FALSE;
		WarpzoneNet::setOnline(FALSE);
		TheShell->push("Menus/LanLobbyMenu.wnd");
	}
}

// the game is hosted on the LAN preferences' map: make it one with a start spot for every player
// (the host's last map otherwise; the smallest official map that fits)
static void ensureMapForPlayers(Int players)
{
	if (!TheMapCache)
		return;
	LANPreferences pref;
	const AsciiString current = pref.getPreferredMap();
	TheMapCache->updateCache();
	MapCache::iterator it = TheMapCache->find(current);
	if (it != TheMapCache->end() && it->second.m_numPlayers >= players)
		return;
	AsciiString best;
	Int bestPlayers = 1000;
	for (it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		const MapMetaData &md = it->second;
		if (md.m_isMultiplayer && md.m_isOfficial && md.m_numPlayers >= players && md.m_numPlayers < bestPlayers)
		{
			best = it->first;
			bestPlayers = md.m_numPlayers;
		}
	}
	if (best.isEmpty())
		return;
	fprintf(stderr, "Warpzone: split screen: map %s (%d start spots) for %d players\n", best.str(), bestPlayers, players);
	pref["Map"] = AsciiStringToQuotedPrintable(best);
	pref.write();
}

void lanLobbyUpdate()
{
	if (!WarpzoneSplit::active() || !TheLAN || !s_wantGame)
		return;
	if (TheLAN->GetMyGame() != nullptr)
	{
		s_wantGame = FALSE;
		s_lobbyFrames = 0;
		return;
	}
	// give the lobby a moment to come up and hear the announcements; players join in their
	// order (player 2 first), so the slots read in the order of the windows
	if (++s_lobbyFrames < (UnsignedInt)(30 + 45 * (WarpzoneSplit::index() > 1 ? WarpzoneSplit::index() - 2 : 0)))
		return;
	if (WarpzoneSplit::isHost())
	{
		s_wantGame = FALSE;
		s_lobbyFrames = 0;
		ensureMapForPlayers(WarpzoneSplit::count());
		TheLAN->RequestGameCreate(UnicodeString::TheEmptyString, FALSE);
		return;
	}
	// player 1 is CNC_INSTANCE=1: 127.0.0.1
	LANGameInfo *game = TheLAN->LookupGameByHost((127u << 24) | 1u);
	Bool open = FALSE;
	for (Int i = 0; game && i < MAX_SLOTS; ++i)
		if (game->getLANSlot(i) && game->getLANSlot(i)->isOpen())
			open = TRUE;
	if (game && open && (s_lobbyFrames % 30) == 0)
	{
		// join; if the game is full or starting, try again with its next announcement
		TheLAN->RequestGameJoin(game);
	}
}

Int playersToStart()
{
	Int n = 0;
	if (const char *e = getenv("CNC_SPLIT_PLAYERS"))
		n = atoi(e);
	if (n <= 0)
		n = Gamepad::connectedCount();
	if (n < 2)
		n = 2;
	if (n > WarpzoneSplit::MAX_PLAYERS)
		n = WarpzoneSplit::MAX_PLAYERS;
	return n;
}

} // namespace SplitScreen
