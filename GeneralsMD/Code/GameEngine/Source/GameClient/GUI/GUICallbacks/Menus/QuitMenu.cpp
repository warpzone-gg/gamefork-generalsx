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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: QuitMenu.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: Quit menu window callbacks
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/WarpzoneServices.h"
#include "Common/WarpzoneVanilla.h"

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/DisconnectMenu.h"
#include "GameLogic/ScriptEngine.h"
#include "Common/GameUtility.h"
#include "Common/WarpzoneSpectate.h"
#include "Common/WarpzoneText.h"
#include "GameNetwork/GameInfo.h"



// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static WindowLayout *quitMenuLayout = nullptr;
static WindowLayout *fullQuitMenuLayout = nullptr;
static WindowLayout *noSaveLoadQuitMenuLayout = nullptr;

static Bool isVisible = FALSE;

static GameWindow *quitConfirmationWindow = nullptr;

//external declarations of the Gadgets the callbacks can use
static WindowLayout *saveLoadMenuLayout = nullptr;

static GameWindow *buttonRestartWin	= nullptr;
static GameWindow *buttonSaveLoadWin = nullptr;
static GameWindow *buttonOptionsWin = nullptr;
static GameWindow *buttonExitWin = nullptr;

static NameKeyType buttonExit = NAMEKEY_INVALID;
static NameKeyType buttonRestart = NAMEKEY_INVALID;
static NameKeyType buttonReturn = NAMEKEY_INVALID;
static NameKeyType buttonOptions = NAMEKEY_INVALID;
static NameKeyType buttonSaveLoad = NAMEKEY_INVALID;

extern SkirmishGameInfo *TheChallengeGameInfo;

// Warpzone: resume from a replay. PLAY FROM HERE in a replay's menu turns the replay into a
// skirmish at the frame it shows: the player being watched becomes yours, the AI plays every
// other human's side (Player::takeOverByAI, as for a dropped player). Watching nobody: the AI
// plays every side and you watch on. The game is no longer recorded and counts for nothing.
static GameWindow *buttonResumeWin = nullptr;
static NameKeyType buttonResume = NAMEKEY_INVALID;

static Bool canResumeReplay()
{
	if (WarpzoneVanilla::active())
		return FALSE;
	return TheGameLogic->isInReplayGame() && TheRecorder->isPlaybackMode() && !TheRecorder->isLiveFeed()
		&& TheRecorder->isMultiplayer() && !WarpzoneSpectate::watching() && !TheGameLogic->isLoadingMap()
		&& TheVictoryConditions->getEndFrame() == 0;
}

static Bool playableSide(Player *p)
{
	return p != nullptr && p != ThePlayerList->getNeutralPlayer() && !p->isPlayerObserver() && p->getPlayerTemplate() != nullptr
		&& p->getPlayerTemplate()->isPlayableSide() && p->isPlayerActive();
}

static void resumeReplayHere()
{
	if (!canResumeReplay())
		return;
	// the player being watched: observed (player view) or just picked in the observer list
	Player *seat = TheControlBar->getObservedPlayer();
	if (seat == nullptr)
		seat = TheControlBar->getObserverLookAtPlayer();
	if (!playableSide(seat) || seat->isArchonFollower())
		seat = nullptr;

	// the replay's setup becomes the skirmish's (saves and the score screen read it)
	const GameInfo *src = TheRecorder->getGameInfo();
	if (TheSkirmishGameInfo == nullptr)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (const GameSlot *slot = src->getConstSlot(i))
			TheSkirmishGameInfo->setSlot(i, *slot);
	TheSkirmishGameInfo->setMap(src->getMap());
	TheSkirmishGameInfo->setMapCRC(src->getMapCRC());
	TheSkirmishGameInfo->setMapSize(src->getMapSize());
	TheSkirmishGameInfo->setSeed(src->getSeed());
	TheSkirmishGameInfo->setStartingCash(src->getStartingCash());
	TheSkirmishGameInfo->setSuperweaponRestriction(src->getSuperweaponRestriction());
	const Int seatSlot = seat ? ThePlayerList->getSlotIndex(seat->getPlayerIndex()) : -1;
	GameSlot *mine = seatSlot >= 0 ? TheSkirmishGameInfo->getSlot(seatSlot) : nullptr;
	const Bool botSeat = seat && seat->getPlayerType() == PLAYER_COMPUTER;
	if (mine && botSeat)
		mine->setState(SLOT_PLAYER, seat->getPlayerDisplayName(), 0x7F00FE01u);	// a bot's seat: now a human's
	TheSkirmishGameInfo->setLocalIP(mine ? mine->getIP() : 0xFFFFFFFFu);	// watching: no slot of ours
	TheSkirmishGameInfo->enterGame();
	TheGameInfo = TheSkirmishGameInfo;

	TheRecorder->detachPlayback();
	TheGameLogic->setGameMode(GAME_SKIRMISH);
	Warpzone::setResumedFromReplay(TRUE);

	Int bots = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p != seat && playableSide(p) && p->getPlayerType() == PLAYER_HUMAN && !p->isArchonFollower())
		{
			p->takeOverByAI();
			++bots;
		}
	}
	if (botSeat)
		seat->setPlayerType(PLAYER_HUMAN, TRUE);	// you take the bot's seat: its AI stops
	TheInGameUI->hideReplayControls();
	if (seat)
		rts::changeLocalPlayer(seat);
	TheVictoryConditions->localPlayerChanged();
	fprintf(stderr, "Warpzone: resumed the replay at frame %u as %s, the AI took %d side(s)\n", TheGameLogic->getFrame(),
		seat ? seat->getPlayerName().str() : "(watching)", bots);
	TheInGameUI->message(seat
		? WarpzoneText::get("cnc-resume-playing", L"You play on as { $name }; the AI plays the other sides.", WarpzoneText::Arg("name", seat->getPlayerDisplayName()))
		: WarpzoneText::get("cnc-resume-watching", L"The AI plays every side on; you watch."));
}

// the button, made once per menu layout like the stock ones (a copy of RESTART below EXIT)
static void showResumeButton()
{
	if (buttonResumeWin == nullptr && canResumeReplay() && buttonRestartWin && buttonExitWin && buttonOptionsWin)
	{
		buttonResume = TheNameKeyGenerator->nameToKey("QuitNoSave.wnd:ButtonWarpzoneResume");
		GameWindow *like = buttonRestartWin;
		GameWindow *parent = like->winGetParent();
		Int px = 0, py = 0, pw = 0, ph = 0, ex, ey, w, h;
		if (parent)
		{
			parent->winGetScreenPosition(&px, &py);
			parent->winGetSize(&pw, &ph);
		}
		buttonExitWin->winGetScreenPosition(&ex, &ey);
		like->winGetSize(&w, &h);
		// below the lowest stock button (RETURN TO GAME is under EXIT), one row further (the
		// smallest distance between two stock buttons), the frame grows to hold it
		Int lowest = ey;
		Int ys[4], n = 0;
		GameWindow *stock[] = { buttonRestartWin, buttonOptionsWin, buttonExitWin, TheWindowManager->winGetWindowFromId(nullptr, buttonReturn) };
		for (GameWindow *b : stock)
		{
			Int bx, by;
			if (b == nullptr)
				continue;
			b->winGetScreenPosition(&bx, &by);
			lowest = max(lowest, by);
			ys[n++] = by;
		}
		Int step = 0;
		for (Int i = 0; i < n; ++i)
			for (Int j = 0; j < n; ++j)
				if (ys[j] - ys[i] >= h && (step == 0 || ys[j] - ys[i] < step))
					step = ys[j] - ys[i];
		if (step < h)
			step = h + 4;
		const Int y = lowest - py + step;
		if (parent && y + h + (step - h) > ph)
			parent->winSetSize(pw, y + h + (step - h));
		WinInstanceData inst;
		inst.init();
		BitSet(inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK);
		inst.setTooltipText(WarpzoneText::get("cnc-resume-tip", L"Play on from here: the player you watch becomes yours, the AI plays the others (watching nobody: the AI plays every side)"));
		buttonResumeWin = TheWindowManager->gogoGadgetPushButton(parent, WIN_STATUS_ENABLED | (like->winGetStatus() & WIN_STATUS_IMAGE),
			ex - px, y, w, h, &inst, nullptr, TRUE);
		if (buttonResumeWin)
		{
			buttonResumeWin->winSetWindowId(buttonResume);
			for (Int i = 0; i < MAX_DRAW_DATA; ++i)
			{
				buttonResumeWin->winSetEnabledImage(i, like->winGetEnabledImage(i));
				buttonResumeWin->winSetEnabledColor(i, like->winGetEnabledColor(i));
				buttonResumeWin->winSetEnabledBorderColor(i, like->winGetEnabledBorderColor(i));
				buttonResumeWin->winSetDisabledImage(i, like->winGetDisabledImage(i));
				buttonResumeWin->winSetDisabledColor(i, like->winGetDisabledColor(i));
				buttonResumeWin->winSetDisabledBorderColor(i, like->winGetDisabledBorderColor(i));
				buttonResumeWin->winSetHiliteImage(i, like->winGetHiliteImage(i));
				buttonResumeWin->winSetHiliteColor(i, like->winGetHiliteColor(i));
				buttonResumeWin->winSetHiliteBorderColor(i, like->winGetHiliteBorderColor(i));
			}
			buttonResumeWin->winSetEnabledTextColors(like->winGetEnabledTextColor(), like->winGetEnabledTextBorderColor());
			buttonResumeWin->winSetDisabledTextColors(like->winGetDisabledTextColor(), like->winGetDisabledTextBorderColor());
			buttonResumeWin->winSetHiliteTextColors(like->winGetHiliteTextColor(), like->winGetHiliteTextBorderColor());
			if (like->winGetFont())
				buttonResumeWin->winSetFont(like->winGetFont());
		}
	}
	if (buttonResumeWin)
	{
		GadgetButtonSetText(buttonResumeWin, WarpzoneText::get("cnc-resume-button", L"PLAY FROM HERE"));
		buttonResumeWin->winHide(!canResumeReplay());
	}
}

static void initGadgetsFullQuit()
{
	buttonExit = TheNameKeyGenerator->nameToKey( "QuitMenu.wnd:ButtonExit" );
	buttonRestart = TheNameKeyGenerator->nameToKey( "QuitMenu.wnd:ButtonRestart" );
	buttonReturn = TheNameKeyGenerator->nameToKey( "QuitMenu.wnd:ButtonReturn" );
	buttonOptions = TheNameKeyGenerator->nameToKey( "QuitMenu.wnd:ButtonOptions" );
	buttonSaveLoad = TheNameKeyGenerator->nameToKey( "QuitMenu.wnd:ButtonSaveLoad" );

	buttonRestartWin	= TheWindowManager->winGetWindowFromId( nullptr, buttonRestart );
	buttonSaveLoadWin = TheWindowManager->winGetWindowFromId( nullptr, buttonSaveLoad );
	buttonOptionsWin = TheWindowManager->winGetWindowFromId( nullptr, buttonOptions );
	buttonExitWin = TheWindowManager->winGetWindowFromId( nullptr, buttonExit );
}

static void initGadgetsNoSaveQuit()
{
	buttonExit = TheNameKeyGenerator->nameToKey( "QuitNoSave.wnd:ButtonExit" );
	buttonRestart = TheNameKeyGenerator->nameToKey( "QuitNoSave.wnd:ButtonRestart" );
	buttonReturn = TheNameKeyGenerator->nameToKey( "QuitNoSave.wnd:ButtonReturn" );
	buttonOptions = TheNameKeyGenerator->nameToKey( "QuitNoSave.wnd:ButtonOptions" );
	buttonSaveLoad = NAMEKEY_INVALID;

	buttonRestartWin	= TheWindowManager->winGetWindowFromId( nullptr, buttonRestart );
	buttonOptionsWin = TheWindowManager->winGetWindowFromId( nullptr, buttonOptions );
	buttonSaveLoadWin = nullptr;
	buttonExitWin = TheWindowManager->winGetWindowFromId( nullptr, buttonExit );

}

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////

void destroyQuitMenu()
{
  // destroy the quit menu
	quitConfirmationWindow = nullptr;
	if(fullQuitMenuLayout)
	{
		fullQuitMenuLayout->destroyWindows();
		deleteInstance(fullQuitMenuLayout);
		fullQuitMenuLayout = nullptr;
	}
	buttonResumeWin = nullptr;	// a child of the layout below
	if(noSaveLoadQuitMenuLayout)
	{
		noSaveLoadQuitMenuLayout->destroyWindows();
		deleteInstance(noSaveLoadQuitMenuLayout);
		noSaveLoadQuitMenuLayout = nullptr;
	}
	quitMenuLayout = nullptr;
	isVisible = FALSE;
	Warpzone::warpMenuClosed();

	TheInGameUI->setQuitMenuVisible(FALSE);
}

/**
 *  quits the program
 */
static void exitQuitMenu()
{
	TheGameLogic->quit(FALSE);
  // destroy the quit menu
	destroyQuitMenu();
}
static void noExitQuitMenu()
{
	quitConfirmationWindow = nullptr;
}

static void quitToDesktopQuitMenu()
{
	TheGameLogic->quit(TRUE);
  // destroy the quit menu
	destroyQuitMenu();
}

static void surrenderQuitMenu()
{
  // destroy the quit menu
	destroyQuitMenu();

	if (TheVictoryConditions->isLocalAlliedVictory())
		return;

	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
	msg->appendBooleanArgument(TRUE);

	TheInGameUI->setClientQuiet( TRUE );
}

static void restartMissionMenu()
{
	// destroy the quit menu
	destroyQuitMenu();

	GameMode gameMode = TheGameLogic->getGameMode();
	AsciiString mapName = TheGlobalData->m_mapName;

	// TheSuperHackers @bugfix Caball009 07/02/2026 Reuse the previous seed value for the new skirmish match to prevent mismatches.
	// Campaign, challenge, and skirmish single-player scenarios all use GAME_SINGLE_PLAYER and are expected to use 0 as seed value.
	DEBUG_ASSERTCRASH((TheSkirmishGameInfo != nullptr) == (gameMode == GAME_SKIRMISH), ("Unexpected game mode on map / mission restart"));
	const Int seed = TheSkirmishGameInfo ? TheSkirmishGameInfo->getSeed() : 0;

	//
	// if the map name was from a save game it will have "Save/" at the front of it,
	// we want to go back to the original pristine map string for the map name when restarting
	//
	if (TheGameState->isInSaveDirectory(mapName))
		mapName = TheGameState->getPristineMapName();

	// End the current game
	AsciiString replayFile = TheRecorder->getCurrentReplayFilename();
	if (TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
	{
		TheRecorder->stopRecording();
	}

	Int rankPointsStartedWith = TheGameLogic->getRankPointsToAddAtGameStart();// must write down before reset
	GameDifficulty diff = TheScriptEngine->getGlobalDifficulty();
	Int fps = TheFramePacer->getFramesPerSecondLimit();

	TheGameLogic->clearGameData(FALSE);
	TheGameEngine->setQuitting(FALSE);

	// GeneralsX @bugfix fbraz3 02/11/2026 Re-initialize TheChallengeGameInfo on mission restart in General's Challenge (#328, #390)
	if (TheCampaignManager && TheCampaignManager->getCurrentCampaign() && TheCampaignManager->getCurrentCampaign()->isChallengeCampaign())
	{
		if (!TheChallengeGameInfo)
		{
			TheChallengeGameInfo = NEW SkirmishGameInfo;
		}
		TheChallengeGameInfo->init();
		TheChallengeGameInfo->clearSlotList();
		TheChallengeGameInfo->reset();
		TheChallengeGameInfo->enterGame();
		TheChallengeGameInfo->setMap(mapName);

		Int templateNum = TheChallengeGenerals ? TheChallengeGenerals->getCurrentPlayerTemplateNum() : 0;
		const PlayerTemplate *playerTemplate = ThePlayerTemplateStore->getNthPlayerTemplate(templateNum);
		GameSlot slot;
		slot.setState(SLOT_PLAYER, playerTemplate ? playerTemplate->getDisplayName() : UnicodeString::TheEmptyString);
		slot.setPlayerTemplate(templateNum);
		TheChallengeGameInfo->setSlot(0, slot);
	}

	if (replayFile.isNotEmpty())
	{
		TheRecorder->playbackFile(replayFile);
	}
	else
	{
		// send a message to the logic for a new game
		TheWritableGlobalData->m_pendingFile = mapName;
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
		msg->appendIntegerArgument((Int)gameMode);
		msg->appendIntegerArgument(diff);
		msg->appendIntegerArgument(rankPointsStartedWith);
		msg->appendIntegerArgument(fps);
		DEBUG_LOG(("Restarting game mode %d, Diff=%d, RankPoints=%d", (Int)gameMode,
																																		TheScriptEngine->getGlobalDifficulty(),
																																		rankPointsStartedWith)
							);

		InitRandom(seed);
	}
	//TheTransitionHandler->remove("QuitFull"); //KRISMORNESS ADD
	//quitMenuLayout = nullptr; //KRISMORNESS ADD
	//isVisible = TRUE; //KRISMORNESS ADD
	//HideQuitMenu();	//KRISMORNESS ADD
	TheInGameUI->setClientQuiet( TRUE );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void HideQuitMenu()
{
	// Note: This is called as a safety a lot, without checking for the presence of the quit menu.
	// So don't do anything that counts on that menu actually being here.
	if(!isVisible)
		return;
	if(quitMenuLayout && quitMenuLayout == noSaveLoadQuitMenuLayout)
		TheTransitionHandler->reverse("QuitNoSaveBack");
	else if( quitMenuLayout && quitMenuLayout == fullQuitMenuLayout)
		TheTransitionHandler->reverse("QuitFullBack");

	TheInGameUI->setQuitMenuVisible( FALSE );
	isVisible = FALSE;
	Warpzone::warpMenuClosed();
	if (quitConfirmationWindow)
		TheWindowManager->winDestroy(quitConfirmationWindow);
	quitConfirmationWindow = nullptr;
	if ( !TheGameLogic->isInMultiplayerGame() )
			TheGameLogic->setGamePaused(FALSE);

}

Bool canOpenQuitMenu()
{
	return (TheGameEngine != nullptr && TheGameEngine->isActive() &&
		TheGameLogic != nullptr &&
		(!TheInGameUI || !TheInGameUI->isQuitMenuVisible()) &&
		!TheGameLogic->isLoadingMap() &&
		!TheGameLogic->isLoadingSave() &&
		!TheGameLogic->isIntroMoviePlaying() &&
		(TheScriptEngine == nullptr || !TheScriptEngine->isGameEnding()));
}

//-------------------------------------------------------------------------------------------------
/** Toggle visibility of the quit menu */
//-------------------------------------------------------------------------------------------------
void ToggleQuitMenu()
{
	if (!isVisible && !canOpenQuitMenu())
		return;

	// BGC- If we are currently in the disconnect screen, don't let the quit menu come up.
	if (TheDisconnectMenu != nullptr) {
		if (TheDisconnectMenu->isScreenVisible() == TRUE) {
			return;
		}
	}

	// BGC- this is kind of hackish, but its the safest way to do it I think.
	// Basically we're seeing if either the save/load window or the options window is up
	// and if one of them is, we quit out of them rather than toggle the quit menu.
	if (TheShell->getOptionsLayout(FALSE) != nullptr) {
		WindowLayout *optLayout = TheShell->getOptionsLayout(FALSE);
		GameWindow *optionsParent = optLayout->getFirstWindow();
		DEBUG_ASSERTCRASH(optionsParent != nullptr, ("Not able to get the options layout parent window"));
		GameWindow *optionsBack = TheWindowManager->winGetWindowFromId(optionsParent, TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonBack" ));
		DEBUG_ASSERTCRASH(optionsBack != nullptr, ("Not able to get the back button window from the options menu"));
		TheWindowManager->winSendSystemMsg(optLayout->getFirstWindow(), GBM_SELECTED, (WindowMsgData)optionsBack, 0);
		return;
	}
	if ((saveLoadMenuLayout != nullptr) && (saveLoadMenuLayout->isHidden() == FALSE))
	{
		GameWindow *saveLoadParent = saveLoadMenuLayout->getFirstWindow();
		DEBUG_ASSERTCRASH(saveLoadParent != nullptr, ("Not able to get the save/load layout parent window"));
		GameWindow *saveLoadBack = TheWindowManager->winGetWindowFromId(saveLoadParent, TheNameKeyGenerator->nameToKey( "PopupSaveLoad.wnd:ButtonBack" ));
		DEBUG_ASSERTCRASH(saveLoadBack != nullptr, ("Not able to get the back button window from the save/load menu"));
		TheWindowManager->winSendSystemMsg(saveLoadMenuLayout->getFirstWindow(), GBM_SELECTED, (WindowMsgData)saveLoadBack, 0);
		saveLoadMenuLayout = nullptr;
		return;
	}

	// if we're visible hide our quit menu
	if(isVisible && quitMenuLayout)
	{

		isVisible = FALSE;
		Warpzone::warpMenuClosed();

		if (quitConfirmationWindow)
			TheWindowManager->winDestroy(quitConfirmationWindow);
		quitConfirmationWindow = nullptr;

		if ( !TheGameLogic->isInMultiplayerGame() )
			TheGameLogic->setGamePaused(FALSE);
		if(quitMenuLayout && quitMenuLayout == noSaveLoadQuitMenuLayout)
			TheTransitionHandler->reverse("QuitNoSaveBack");
		else if( quitMenuLayout && quitMenuLayout == fullQuitMenuLayout )
		{
			TheTransitionHandler->reverse("QuitFullBack");
			//begin KRISMORNESS
			//TheTransitionHandler->reverse("QuitFull");
			//if( TheTransitionHandler->areTransitionsEnabled() )
			//else
			//{
			//	TheTransitionHandler->remove("QuitFull");
			//	quitMenuLayout = nullptr;
			//	isVisible = TRUE;
			//	HideQuitMenu();
			//}
			//end KRISMORNESS
		}
	}
	else
	{

		TheMouse->setCursor( Mouse::ARROW );

		TheControlBar->hidePurchaseScience();
		if ( TheGameLogic->isInMultiplayerGame()  || TheGameLogic->isInReplayGame() )
		{
			// we don't want to show the save load button.
			if(!noSaveLoadQuitMenuLayout)
				noSaveLoadQuitMenuLayout = TheWindowManager->winCreateLayout( "Menus/QuitNoSave.wnd" );
			quitMenuLayout = noSaveLoadQuitMenuLayout;
			initGadgetsNoSaveQuit();
			showResumeButton();
			TheTransitionHandler->remove("QuitNoSave");
			TheTransitionHandler->setGroup("QuitNoSave");
		}
		else
		{
			if(!fullQuitMenuLayout)
				fullQuitMenuLayout= TheWindowManager->winCreateLayout( "Menus/QuitMenu.wnd" );
			quitMenuLayout = fullQuitMenuLayout;
			initGadgetsFullQuit();
			TheTransitionHandler->remove("QuitFull");
			TheTransitionHandler->setGroup("QuitFull");
		}

		// load the quit menu from the layout file if needed
		if( quitMenuLayout == nullptr )
		{
			DEBUG_CRASH(("Could not load a quit menu layout"));
			isVisible = FALSE;
			TheInGameUI->setQuitMenuVisible(FALSE);
			return;
		}

		//quitMenuLayout->hide(FALSE);

		// if we are watching a cinematic, we need to disable the save/load button
		// because the save load window doesn't fit in the screen in letterbox mode.
		if (TheInGameUI->getInputEnabled() == FALSE) {
			if(buttonSaveLoadWin)
				buttonSaveLoadWin->winEnable(FALSE);
			buttonOptionsWin->winEnable(FALSE);
		} else if (buttonSaveLoadWin)
		{
			if(buttonSaveLoadWin)
				buttonSaveLoadWin->winEnable(TRUE);
			buttonOptionsWin->winEnable(TRUE);
		}

		// Disable the restart, load, save, etc buttons in network games
		if ( TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame() )
		{
			buttonRestartWin->winEnable(TRUE);
			if (TheGameLogic->isInSkirmishGame() == FALSE) {
				GadgetButtonSetText(buttonRestartWin, TheGameText->fetch("GUI:Surrender"));

			}

			if (TheGameLogic->isInSkirmishGame() == TRUE) {
				TheGameLogic->setGamePaused(TRUE);
			}
			if (Warpzone::resumedFromReplay())
				buttonRestartWin->winEnable(FALSE);	// played on from a replay: there is no start to go back to

			if ((!ThePlayerList->getLocalPlayer()->isPlayerActive() || TheVictoryConditions->isLocalAlliedVictory()) &&
						(TheGameLogic->isInSkirmishGame() == FALSE))
			{
				buttonRestartWin->winEnable(FALSE); // can't surrender when you're dead
			}
		}
		else
		{
			buttonRestartWin->winEnable(TRUE);
			if(!TheGameLogic->isInReplayGame())
			{
				GadgetButtonSetText(buttonRestartWin, TheGameText->fetch("GUI:RestartMission"));
				GadgetButtonSetText(buttonExitWin, TheGameText->fetch("GUI:ExitMission"));

			}
			//if we're not in a multiplayer game, pause the game
			TheGameLogic->setGamePaused(TRUE);
		}


		if (quitConfirmationWindow)
			TheWindowManager->winDestroy(quitConfirmationWindow);
		quitConfirmationWindow = nullptr;
		HideDiplomacy();
		HideInGameChat();
		TheControlBar->hidePurchaseScience();
		isVisible = TRUE;

		// Warpzone warp mode: this is the warp menu (summary, players, switch game)
		if (Warpzone::isWarp() && quitMenuLayout == fullQuitMenuLayout)
		{
			GameWindow *returnWin = TheWindowManager->winGetWindowFromId( nullptr, buttonReturn );
			Warpzone::warpMenuOpened(returnWin, buttonRestartWin, buttonSaveLoadWin, buttonOptionsWin, buttonExitWin);
		}
	}

	TheInGameUI->setQuitMenuVisible(isVisible);

}

//-------------------------------------------------------------------------------------------------
/** Quit menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType QuitMenuSystem( GameWindow *window, UnsignedInt msg,
																		 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{

			break;

		}

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{

			break;

		}

		// Warpzone warp menu: takes the keyboard focus for its hotkeys (M, G, Q)
		case GWM_INPUT_FOCUS:
		{
			if (mData1 == TRUE && Warpzone::isWarp())
				*(Bool *)mData2 = TRUE;
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			// Warpzone warp menu: its own actions on these buttons
			if (Warpzone::isWarp())
			{
				Int which = -1;
				if (controlID == buttonReturn) which = 0;
				else if (controlID == buttonRestart) which = 1;
				else if (controlID == buttonSaveLoad) which = 2;
				else if (controlID == buttonOptions) which = 3;
				else if (controlID == buttonExit) which = 4;
				if (which >= 0 && Warpzone::warpMenuButton(which))
					break;
			}

			if( buttonResumeWin && controlID == buttonResume )
			{
				ToggleQuitMenu();
				resumeReplayHere();
				break;
			}
      if( controlID == buttonSaveLoad )
      {

				//
        // these commented lines (12-11-2002) will allow access to load only when were
        // viewing an in-game cinema ... but it's brittle, so I'm disableing it for
        // now and just using the grey button for the whole save/load button for now
        // during a cinema
        //

//				SaveLoadLayoutType layoutType = SLLT_SAVE_AND_LOAD;

				//
				// if input is disabled we are in an in-game cinematic and can load only, since we
				// are in the quit menu we are paused and therefore input is disabled all
				// the time ... in order to figure out if the *game* has input disabled we need
				// to query for the input enabled memory in the game logic which represents the
				// input enabled status of the game if we were not currently paused
				//
//				if( TheGameLogic->getInputEnabledMemory() == FALSE )
//					layoutType = SLLT_LOAD_ONLY;

        saveLoadMenuLayout = TheShell->getSaveLoadMenuLayout();
//				saveLoadMenuLayout->runInit( &layoutType );
				saveLoadMenuLayout->runInit();
				saveLoadMenuLayout->hide( FALSE );
				saveLoadMenuLayout->bringForward();
      }
			else if( controlID == buttonExit )
			{
        quitConfirmationWindow = QuitMessageBoxYesNo(TheGameText->fetch("GUI:QuitPopupTitle"), TheGameText->fetch("GUI:QuitPopupMessage"),/*quitCallback*/exitQuitMenu,noExitQuitMenu);
			}
			else if( controlID == buttonReturn )
			{

				// hide this menu
				ToggleQuitMenu();

			}
			else if( buttonOptions == controlID )
			{
				WindowLayout *optLayout = TheShell->getOptionsLayout(TRUE);
				DEBUG_ASSERTCRASH(optLayout != nullptr, ("options menu layout is null"));
				optLayout->runInit();
				optLayout->hide(FALSE);
				optLayout->bringForward();
			}
//			else if( controlID == buttonQuitToDesktop )
//			{
//				quitConfirmationWindow = MessageBoxYesNo(TheGameText->fetch("GUI:QuitPopupTitle"), TheGameText->fetch("GUI:QuitToDesktopConf"),/*quitCallback*/quitToDesktopQuitMenu,noExitQuitMenu);
//
//			}  // end else if
			else if( controlID == buttonRestart )
			{
				if ( TheGameLogic->isInMultiplayerGame() )
				{
					// we really want to surrender
					quitConfirmationWindow = MessageBoxYesNo(TheGameText->fetch("GUI:SurrenderConfirmationTitle"),
																			TheGameText->fetch("GUI:SurrenderConfirmation"),
																			/*quitCallback*/surrenderQuitMenu,noExitQuitMenu);
				}
				else
				{
					//we really want to restart
					quitConfirmationWindow = MessageBoxYesNo(TheGameText->fetch("GUI:RestartConfirmationTitle"),
																			TheGameText->fetch("GUI:RestartConfirmation"),
																			/*quitCallback*/restartMissionMenu,noExitQuitMenu);
				}
			}

			break;

		}

		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}
