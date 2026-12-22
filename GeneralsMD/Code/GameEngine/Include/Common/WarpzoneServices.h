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

// WarpzoneServices.h /////////////////////////////////////////////////////////
// Warpzone: the player's account (per-account saves synced to the cloud), warp
// mode (resume the last game or start a skirmish with the last settings), the
// warp menu (ESC in warp mode) and leaderboards. Everything is a no-op when the
// game was built without libwarpzone or CNC_NO_WARPZONE=1 is set.
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class GameWindow;
class OptionPreferences;

namespace Warpzone
{
	/// GlobalData: the account's own user data folder (settings, saves, replays),
	/// given the stock one, which the first account adopts once. Empty: use the stock one.
	AsciiString userDataDir(const AsciiString &legacyDir);
	/// GlobalData constructor: the launcher's common display mode (TRUE: windowed; borderless and
	/// fullscreen are the engine's fullscreen). -win / -nowin still override it.
	Bool commonWindowed(Bool current);
	/// GlobalData user preferences, before they are read: the launcher's common resolution and
	/// volumes go into Options.ini when they changed in the launcher since they were last applied
	/// (in-game changes stay until then).
	void applyCommonSettings(OptionPreferences &prefs);
	/// Called at the end of the engine-init command line pass (warp mode skips the intro).
	void applyCommandLine();

	Bool enabled();
	/// The account's Warpzone player name (empty: none yet). The LAN name when the player set none.
	UnicodeString accountName();
	/// Score screen: stats / Generals' Challenge progress were written: sync them to the account.
	void onProgressChanged();
	/// The game runs in warp mode (--warpzone-warp, the launcher's Warp button, or the main menu's).
	Bool isWarp();

	/// Every frame, from GameEngine::update.
	void update();
	/// The engine leaves its main loop: in warp mode a running game is saved first.
	void onEngineQuit();

	/// GameClient: intro done and the shell is up. TRUE when warp mode took over the start.
	Bool onShellReady();
	/// Main menu: the Warp button.
	void warpNow();
	/// Skirmish options menu: start the game at once (set by warp mode).
	Bool takeAutoStartSkirmish();
	/// A new skirmish was started from the options menu.
	void onSkirmishStarted();

	/// GameState: a save game was written / deleted.
	void onGameSaved(const AsciiString &filename, const AsciiString &filepath, const UnicodeString &desc);
	void onSaveDeleted(const AsciiString &filename);

	/// Score screen, skirmish: the local player won or lost (leaderboards, warp state).
	void onSkirmishFinished(Bool victory, UnsignedInt frames);

	// ---- achievements ([[achievements]] in the descriptor) --------------------
	/// Unlock on this window's account (a split-screen window plays as its own account; guests
	/// earn nothing). Offline too: libwarpzone keeps it in the account's journal and sends it
	/// when a server answers. Nothing while a replay plays, a spectator watches, in a headless
	/// bot match or in a game played on from a replay. TRUE: new on this machine.
	Bool unlockAchievement(const char *id);
	/// The names of the achievements unlocked since the last call, for the score screen ("": none).
	UnicodeString takeUnlockedText();

	// ---- resume from a replay ---------------------------------------------------
	/// The running game was played on from a replay (QuitMenu's PLAY FROM HERE): no stats,
	/// leaderboards or achievements, no restart. Cleared when a new game starts.
	void setResumedFromReplay(Bool on);
	Bool resumedFromReplay();

	// ---- warp menu (the in-game ESC menu in warp mode) -----------------------
	/// QuitMenu: the menu just opened; relabel its buttons and add the summary.
	void warpMenuOpened(GameWindow *buttonReturn, GameWindow *buttonRestart, GameWindow *buttonSaveLoad,
		GameWindow *buttonOptions, GameWindow *buttonExit);
	void warpMenuClosed();
	/// A button of the menu: TRUE when warp mode handled it. which: 0 return, 1 restart, 2 save/load, 3 options, 4 exit
	Bool warpMenuButton(Int which);
	/// Save the running game as the warp save (Quit to menu, switch game, change settings).
	Bool saveWarpGame();
}
