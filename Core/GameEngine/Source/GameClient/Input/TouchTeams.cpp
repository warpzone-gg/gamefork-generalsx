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

// TouchTeams.cpp ///////////////////////////////////////////////////////////////////////////////
// Warpzone: control-group buttons for touch screens, see TouchTeams.h.
// The buttons are plain GUI windows (they eat the touch, so it never reaches the map). The touch
// translator (SDL3GameEngine.cpp) turns a tap into a left click and a long press into a right
// click; the groups are the engine's own hotkey squads, so keys 1-5 and the buttons share them.
/////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/TouchTeams.h"

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"

#include <cstdlib>
#include <cstdint>
#include <map>

namespace
{
const Int MAX_BUTTONS = 5;
const Int FIRST_GROUP = 1;	// button i = hotkey group i+1 (keys 1-5)

struct Button
{
	Int count = 0;					// live members of the group
	const Image *image = nullptr;	// cameo of the most common member
	UnsignedInt flashUntil = 0;	// assigned: frame up to which the frame lights up
	DisplayString *number = nullptr;
	DisplayString *members = nullptr;
	Int shownCount = -1;
};

Button s_buttons[ MAX_BUTTONS ];
Int s_pressed = -1;
Int s_fontHeight = 0;
UnsignedInt s_frame = 0;

Bool enabled()
{
	static Int e = -1;
	if( e < 0 )
	{
#if defined(__ANDROID__)
		e = 1;
#else
		const char *v = getenv( "WARPZONE_TOUCH_UI" );
		e = (v && v[ 0 ] == '1') ? 1 : 0;
#endif
	}
	return e == 1;
}

NameKeyType windowId( Int i )
{
	AsciiString name;
	name.format( "WarpzoneTouchTeam%d", i + 1 );
	return TheNameKeyGenerator->nameToKey( name );
}

GameWindow *findWindow( Int i )
{
	return TheWindowManager->winGetWindowFromId( nullptr, windowId( i ) );
}

/** Top edge of the control bar on screen, or -1 if it is not shown. */
Int controlBarTop()
{
	GameWindow *w = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" ) );
	if( !w || w->winIsHidden() )
		return -1;
	Int x, y;
	w->winGetScreenPosition( &x, &y );
	return y;
}

void sendMeta( Int base, Int i )
{
	TheMessageStream->appendMessage( (GameMessage::Type)(base + FIRST_GROUP + i) );
}

void assign( Int i )
{
	if( TheInGameUI->getSelectCount() <= 0 )
		return;
	sendMeta( GameMessage::MSG_META_CREATE_TEAM0, i );
	s_buttons[ i ].flashUntil = s_frame + 20;
}

void tap( Int i )
{
	if( s_buttons[ i ].count > 0 )
		sendMeta( GameMessage::MSG_META_SELECT_TEAM0, i );
	else
		assign( i );
}

WindowMsgHandledType buttonInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
{
	const Int i = (Int)(intptr_t)window->winGetUserData();
	if( i < 0 || i >= MAX_BUTTONS )
		return MSG_IGNORED;
	switch( msg )
	{
		case GWM_LEFT_DOWN:
			s_pressed = i;
			break;
		case GWM_LEFT_DOUBLE_CLICK:	// a second tap: select again (the engine jumps to the group)
			s_pressed = -1;
			tap( i );
			break;
		case GWM_LEFT_UP:
			if( s_pressed == i )
				tap( i );
			s_pressed = -1;
			break;
		case GWM_RIGHT_DOWN:	// long press
			assign( i );
			break;
		default:
			break;
	}
	return MSG_HANDLED;
}

void buttonDraw( GameWindow *window, WinInstanceData * )
{
	const Int i = (Int)(intptr_t)window->winGetUserData();
	if( i < 0 || i >= MAX_BUTTONS )
		return;
	Button &b = s_buttons[ i ];
	Int x, y, w, h;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &w, &h );

	const Bool filled = b.count > 0;
	const Bool lit = s_frame < b.flashUntil || s_pressed == i;
	TheDisplay->drawFillRect( x, y, w, h, GameMakeColor( 0, 0, 0, filled ? 170 : 110 ) );
	if( filled && b.image )
		TheDisplay->drawImage( b.image, x + 2, y + 2, x + w - 2, y + h - 2 );
	const Color edge = lit ? GameMakeColor( 255, 255, 255, 255 )
		: filled ? GameMakeColor( 230, 190, 60, 230 ) : GameMakeColor( 160, 160, 160, 150 );
	TheDisplay->drawOpenRect( x, y, w, h, lit ? 3.0f : 1.5f, edge );

	const Color white = GameMakeColor( 255, 255, 255, filled ? 255 : 170 );
	const Color shadow = GameMakeColor( 0, 0, 0, 255 );
	if( b.number )
	{
		Int tw, th;
		b.number->getSize( &tw, &th );
		if( filled )
			b.number->draw( x + 4, y + 2, white, shadow );
		else
			b.number->draw( x + (w - tw) / 2, y + (h - th) / 2, white, shadow );
	}
	if( filled && b.members )
	{
		Int tw, th;
		b.members->getSize( &tw, &th );
		b.members->draw( x + w - tw - 4, y + h - th - 2, white, shadow );
	}
}

void refreshGroups( Player *player )
{
	for( Int i = 0; i < MAX_BUTTONS; ++i )
	{
		Button &b = s_buttons[ i ];
		b.count = 0;
		b.image = nullptr;
		Squad *squad = player->getHotkeySquad( FIRST_GROUP + i );
		if( squad == nullptr )
			continue;
		std::map<const ThingTemplate *, Int> kinds;
		const VecObjectPtr &objs = squad->getLiveObjects();
		const ThingTemplate *best = nullptr;
		for( Object *obj : objs )
		{
			if( obj->getControllingPlayer() != player )
				continue;
			++b.count;
			const Int n = ++kinds[ obj->getTemplate() ];
			if( best == nullptr || n > kinds[ best ] )
				best = obj->getTemplate();
		}
		if( best )
			b.image = best->getButtonImage() ? best->getButtonImage() : best->getSelectedPortraitImage();
	}
}

void hideAll()
{
	s_pressed = -1;
	for( Int i = 0; i < MAX_BUTTONS; ++i )
		if( GameWindow *w = findWindow( i ) )
			if( !w->winIsHidden() )
				w->winHide( TRUE );
}

void makeText( Button &b, Int i, Int height )
{
	const Int pt = height < 40 ? 10 : height / 4 > 20 ? 20 : height / 4;
	if( pt != s_fontHeight )
	{
		for( Button &o : s_buttons )
		{
			if( o.number ) TheDisplayStringManager->freeDisplayString( o.number );
			if( o.members ) TheDisplayStringManager->freeDisplayString( o.members );
			o.number = o.members = nullptr;
			o.shownCount = -1;
		}
		s_fontHeight = pt;
	}
	if( b.number == nullptr )
	{
		UnicodeString s;
		s.format( L"%d", FIRST_GROUP + i );
		b.number = TheDisplayStringManager->newDisplayString();
		b.number->setFont( TheFontLibrary->getFont( "Arial", pt, TRUE ) );
		b.number->setText( s );
	}
	if( b.members == nullptr )
	{
		b.members = TheDisplayStringManager->newDisplayString();
		b.members->setFont( TheFontLibrary->getFont( "Arial", pt * 3 / 4 > 8 ? pt * 3 / 4 : 8, TRUE ) );
	}
	if( b.shownCount != b.count )
	{
		UnicodeString s;
		s.format( L"%d", b.count );
		b.members->setText( s );
		b.shownCount = b.count;
	}
}
}

//-------------------------------------------------------------------------------------------------
void TouchTeams::update()
{
	if( !enabled() || !TheWindowManager || !TheDisplay || !TheGameLogic || !ThePlayerList || !TheInGameUI
			|| !TheDisplayStringManager || !TheFontLibrary || (TheGlobalData && TheGlobalData->m_headless) )
		return;
	++s_frame;

	Player *player = ThePlayerList->getLocalPlayer();
	const Int barTop = controlBarTop();
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || (TheRecorder && TheRecorder->isPlaybackMode())
			|| player == nullptr || !player->isPlayerActive() || barTop <= 0 )
	{
		hideAll();
		return;
	}

	if( s_frame % 4 == 0 || s_buttons[ 0 ].number == nullptr )
		refreshGroups( player );

	// one empty button after the last filled one, at most five
	Int shown = 1;
	for( Int i = 0; i < MAX_BUTTONS; ++i )
		if( s_buttons[ i ].count > 0 )
			shown = i + 2;
	if( shown > MAX_BUTTONS )
		shown = MAX_BUTTONS;

	// a column at the left edge between the top messages and the control bar
	const Int height = (Int)TheDisplay->getHeight();
	const Int gap = height / 90 > 3 ? height / 90 : 3;
	const Int top = height * 16 / 100;
	Int size = (barTop - top - gap) / MAX_BUTTONS - gap;
	if( size > height / 10 )
		size = height / 10;
	if( size < 24 )
		size = 24;
	const Int x = gap * 2;
	const Int width = size * 5 / 4;	// the cameos' aspect

	for( Int i = 0; i < MAX_BUTTONS; ++i )
	{
		GameWindow *w = findWindow( i );
		if( i >= shown )
		{
			if( w && !w->winIsHidden() )
				w->winHide( TRUE );
			continue;
		}
		const Int y = top + i * (size + gap);
		if( w == nullptr )
		{
			// not WIN_STATUS_ABOVE: the control bar's tooltip has to cover the buttons
			w = TheWindowManager->winCreate( nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS,
				x, y, width, size, TheWindowManager->getDefaultSystem() );
			if( w == nullptr )
				return;
			w->winSetWindowId( windowId( i ) );
			w->winSetUserData( (void *)(intptr_t)i );
			w->winSetInputFunc( buttonInput );
			w->winSetDrawFunc( buttonDraw );
		}
		Int wx, wy, ww, wh;
		w->winGetScreenPosition( &wx, &wy );
		w->winGetSize( &ww, &wh );
		if( wx != x || wy != y )
			w->winSetPosition( x, y );
		if( ww != width || wh != size )
			w->winSetSize( width, size );
		if( w->winIsHidden() )
			w->winHide( FALSE );
		makeText( s_buttons[ i ], i, size );
	}
}
