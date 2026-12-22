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

// Gamepad.cpp //////////////////////////////////////////////////////////////////////////////////
// Warpzone: controller support, see Gamepad.h.
//
// Layout (Xbox names; PlayStation and Switch pads map by position through SDL / XInput):
//   Left stick   cursor                      Right stick  scroll the map (lists in menus)
//   A            click / select / order      B            cancel, deselect (menus: back)
//   X            select the whole army       Y            cursor to the command bar and back
//   LB (hold)    Ctrl: force fire, with D-pad assign a group
//   RB (hold)    Shift: add to selection, queue waypoints
//   LT / RT      zoom out / in (menus: scroll)
//   D-pad        select control group 1-4 (twice: jump to it)
//   L3           next idle worker            R3           jump to the last event
//   Start        game menu (Esc)             View         show / hide this legend
/////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include "GameClient/Gamepad.h"

#include "Common/FramePacer.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef SAGE_USE_SDL3
#include <SDL3/SDL.h>
#endif
#include "Common/WarpzoneSplit.h"

namespace
{

const Real STICK_DEADZONE = 0.20f;
const UnsignedInt DOUBLE_CLICK_MS = 400;

Real deadzone( Real v, Real dz )
{
	Real a = fabsf( v );
	if( a <= dz )
		return 0.0f;
	Real r = (a - dz) / (1.0f - dz);
	if( r > 1.0f )
		r = 1.0f;
	return v < 0.0f ? -r : r;
}

struct ButtonName { const char *name; Int button; };
const ButtonName BUTTON_NAMES[] =
{
	{ "A", GamepadState::A }, { "B", GamepadState::B }, { "X", GamepadState::X }, { "Y", GamepadState::Y },
	{ "BACK", GamepadState::BACK }, { "VIEW", GamepadState::BACK }, { "START", GamepadState::START },
	{ "LS", GamepadState::LSTICK }, { "RS", GamepadState::RSTICK }, { "LB", GamepadState::LB }, { "RB", GamepadState::RB },
	{ "UP", GamepadState::DUP }, { "DOWN", GamepadState::DDOWN }, { "LEFT", GamepadState::DLEFT }, { "RIGHT", GamepadState::DRIGHT },
};

#ifdef SAGE_USE_SDL3
SDL_Gamepad *s_pad = nullptr;
SDL_Joystick *s_virtualJoy = nullptr;	// scripted pad: a virtual SDL gamepad, so the SDL path is tested too
Bool s_sdlReady = FALSE;

const SDL_GamepadButton SDL_BUTTONS[ GamepadState::BUTTON_COUNT ] =
{
	SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
	SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_GUIDE, SDL_GAMEPAD_BUTTON_START,
	SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
	SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
	SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
};
#endif

#ifdef _WIN32
struct XiGamepad { WORD wButtons; BYTE bLeftTrigger; BYTE bRightTrigger; SHORT sThumbLX; SHORT sThumbLY; SHORT sThumbRX; SHORT sThumbRY; };
struct XiState { DWORD dwPacketNumber; XiGamepad Gamepad; };
typedef DWORD (WINAPI *XInputGetStateFn)( DWORD, XiState * );
XInputGetStateFn s_xinputGetState = nullptr;
Int s_xinputSlot = -1;
const WORD XI_BUTTONS[ GamepadState::BUTTON_COUNT ] =
{
	0x1000, 0x2000, 0x4000, 0x8000,	// A B X Y
	0x0020, 0x0400, 0x0010,			// back, guide (unused), start
	0x0040, 0x0080, 0x0100, 0x0200,	// L3 R3 LB RB
	0x0001, 0x0002, 0x0004, 0x0008,	// d-pad up down left right
};
#endif

}	// namespace

//-------------------------------------------------------------------------------------------------
Gamepad &Gamepad::instance()
{
	static Gamepad s_gamepad;
	return s_gamepad;
}

//-------------------------------------------------------------------------------------------------
Gamepad::Gamepad()
{
	memset( &m_state, 0, sizeof( m_state ) );
	memset( &m_prev, 0, sizeof( m_prev ) );
	memset( &m_scriptState, 0, sizeof( m_scriptState ) );
	m_initialized = FALSE;
	m_legendVisible = TRUE;
	m_subX = m_subY = 0.0f;
	m_wheelAccum = 0.0f;
	m_lastTime = 0;
	m_lastADown = 0;
	m_lastAX = m_lastAY = 0;
	m_onCommandBar = FALSE;
	m_savedX = m_savedY = 0;
	m_returnCheck = 0;
	m_pollRetry = 0;
	m_log = getenv( "CNC_PAD_LOG" ) != nullptr;
	m_script = getenv( "CNC_PAD_SCRIPT" );
	m_scriptFrame = 0;
	m_legendForMenus = FALSE;
	m_legendHeight = 0;
	m_legendCount = 0;
	m_legendBuilt = FALSE;
	for( Int i = 0; i < MAX_LEGEND; ++i )
		m_glyphText[ i ] = m_labelText[ i ] = nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Scripted pad: CNC_PAD_SCRIPT="2.5:lx=1 3:lx=0,+A 3.2:-A" (seconds since the first update).
	* Tokens: lx= ly= rx= ry= lt= rt= (axes) and +NAME / -NAME (press / release a button). */
//-------------------------------------------------------------------------------------------------
void Gamepad::runScript( GamepadState &out )
{
	const Real now = (Real)m_scriptFrame / 1000.0f;
	const char *p = m_script;
	while( p && *p )
	{
		while( *p == ' ' ) ++p;
		if( !*p ) break;
		char *end = nullptr;
		Real t = (Real)strtod( p, &end );
		if( end == p || *end != ':' ) break;
		p = end + 1;
		const char *stepEnd = strchr( p, ' ' );
		if( !stepEnd ) stepEnd = p + strlen( p );
		if( t <= now )
		{
			// apply every token of this step (steps are applied in order, so later ones win)
			while( p < stepEnd )
			{
				const char *tokEnd = p;
				while( tokEnd < stepEnd && *tokEnd != ',' ) ++tokEnd;
				char tok[ 32 ];
				Int n = (Int)(tokEnd - p);
				if( n > 31 ) n = 31;
				memcpy( tok, p, n );
				tok[ n ] = 0;
				if( tok[ 0 ] == '+' || tok[ 0 ] == '-' )
				{
					for( size_t i = 0; i < sizeof( BUTTON_NAMES ) / sizeof( BUTTON_NAMES[ 0 ] ); ++i )
						if( strcmp( tok + 1, BUTTON_NAMES[ i ].name ) == 0 )
						{
							if( tok[ 0 ] == '+' ) m_scriptState.buttons |= 1u << BUTTON_NAMES[ i ].button;
							else m_scriptState.buttons &= ~(1u << BUTTON_NAMES[ i ].button);
						}
				}
				else if( strncmp( tok, "at=", 3 ) == 0 && TheMouse )
				{
					// test helper: put the cursor at x;y (game pixels), as if the stick had moved it there
					Int x = 0, y = 0;
					if( sscanf( tok + 3, "%d;%d", &x, &y ) == 2 )
						mouseMove( x, y );
				}
				else if( n > 3 && tok[ 2 ] == '=' )
				{
					Real v = (Real)atof( tok + 3 );
					if( strncmp( tok, "lx", 2 ) == 0 ) m_scriptState.lx = v;
					else if( strncmp( tok, "ly", 2 ) == 0 ) m_scriptState.ly = v;
					else if( strncmp( tok, "rx", 2 ) == 0 ) m_scriptState.rx = v;
					else if( strncmp( tok, "ry", 2 ) == 0 ) m_scriptState.ry = v;
					else if( strncmp( tok, "lt", 2 ) == 0 ) m_scriptState.lt = v;
					else if( strncmp( tok, "rt", 2 ) == 0 ) m_scriptState.rt = v;
				}
				p = tokEnd < stepEnd ? tokEnd + 1 : stepEnd;
			}
			m_script = *stepEnd ? stepEnd + 1 : stepEnd;	// consumed
		}
		break;	// steps are sorted by time: stop at the first one still in the future
	}
	m_scriptState.connected = TRUE;
	out = m_scriptState;
}

//-------------------------------------------------------------------------------------------------
Bool Gamepad::pollDevice( GamepadState &out )
{
	memset( &out, 0, sizeof( out ) );
	const Bool scripted = getenv( "CNC_PAD_SCRIPT" ) != nullptr;
	GamepadState script;
	if( scripted )
		runScript( script );

#ifdef SAGE_USE_SDL3
	if( !s_sdlReady )
	{
		s_sdlReady = TRUE;
		// split screen: every window reads its own pad, focused or not
		if( WarpzoneSplit::active() )
			SDL_SetHint( SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1" );
		if( !SDL_InitSubSystem( SDL_INIT_GAMEPAD ) )
			fprintf( stderr, "Warpzone: gamepad: SDL_INIT_GAMEPAD failed: %s\n", SDL_GetError() );
		if( scripted )
		{
			SDL_VirtualJoystickDesc desc;
			SDL_INIT_INTERFACE( &desc );
			desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
			desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
			desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
			desc.name = "Warpzone scripted pad";
			SDL_JoystickID id = SDL_AttachVirtualJoystick( &desc );
			s_virtualJoy = id ? SDL_OpenJoystick( id ) : nullptr;
			if( !s_virtualJoy )
				fprintf( stderr, "Warpzone: gamepad: virtual pad failed: %s\n", SDL_GetError() );
		}
	}
	if( s_virtualJoy )
	{
		// feed the scripted state into the virtual pad, then read it back through SDL below
		for( Int b = 0; b < GamepadState::BUTTON_COUNT; ++b )
			SDL_SetJoystickVirtualButton( s_virtualJoy, SDL_BUTTONS[ b ], (script.buttons >> b) & 1 );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_LEFTX, (Sint16)(script.lx * 32767) );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_LEFTY, (Sint16)(script.ly * 32767) );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_RIGHTX, (Sint16)(script.rx * 32767) );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_RIGHTY, (Sint16)(script.ry * 32767) );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, (Sint16)(script.lt * 32767) );
		SDL_SetJoystickVirtualAxis( s_virtualJoy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, (Sint16)(script.rt * 32767) );
	}
	SDL_UpdateGamepads();
	if( s_pad && !SDL_GamepadConnected( s_pad ) )
	{
		fprintf( stderr, "Warpzone: gamepad disconnected\n" );
		SDL_CloseGamepad( s_pad );
		s_pad = nullptr;
	}
	if( !s_pad && m_pollRetry-- == 0 )
	{
		m_pollRetry = 30;
		int count = 0;
		SDL_JoystickID *ids = SDL_GetGamepads( &count );
		// split screen: player N takes the N-th controller (the scripted test pad is always ours)
		const Int want = (WarpzoneSplit::active() && !s_virtualJoy) ? WarpzoneSplit::index() - 1 : 0;
		if( ids && count > want )
		{
			s_pad = SDL_OpenGamepad( ids[ want ] );
			if( s_pad )
				fprintf( stderr, "Warpzone: gamepad connected: %s\n", SDL_GetGamepadName( s_pad ) );
		}
		SDL_free( ids );
	}
	if( !s_pad )
		return FALSE;
	for( Int b = 0; b < GamepadState::BUTTON_COUNT; ++b )
		if( SDL_GetGamepadButton( s_pad, SDL_BUTTONS[ b ] ) )
			out.buttons |= 1u << b;
	out.lx = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_LEFTX ) / 32767.0f;
	out.ly = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_LEFTY ) / 32767.0f;
	out.rx = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_RIGHTX ) / 32767.0f;
	out.ry = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_RIGHTY ) / 32767.0f;
	out.lt = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER ) / 32767.0f;
	out.rt = SDL_GetGamepadAxis( s_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ) / 32767.0f;
	out.connected = TRUE;
	return TRUE;
#elif defined(_WIN32)
	if( scripted )
	{
		out = script;
		return TRUE;
	}
	if( !s_xinputGetState && m_pollRetry != 0xFFFFFFFF )
	{
		const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
		for( Int i = 0; i < 3 && !s_xinputGetState; ++i )
		{
			HMODULE lib = LoadLibraryA( dlls[ i ] );
			if( lib )
				s_xinputGetState = (XInputGetStateFn)GetProcAddress( lib, "XInputGetState" );
		}
		if( !s_xinputGetState )
		{
			m_pollRetry = 0xFFFFFFFF;	// no XInput: never try again
			return FALSE;
		}
	}
	if( !s_xinputGetState )
		return FALSE;
	XiState st;
	if( s_xinputSlot < 0 )
	{
		if( m_pollRetry-- != 0 )
			return FALSE;
		m_pollRetry = 30;	// disconnected slots are slow to query: once a second
		// split screen: player N takes the N-th connected controller
		Int skip = WarpzoneSplit::active() ? WarpzoneSplit::index() - 1 : 0;
		for( Int i = 0; i < 4; ++i )
			if( s_xinputGetState( i, &st ) == 0 && skip-- == 0 )
			{
				s_xinputSlot = i;
				fprintf( stderr, "Warpzone: gamepad connected: XInput %d\n", i );
				break;
			}
		if( s_xinputSlot < 0 )
			return FALSE;
	}
	memset( &st, 0, sizeof( st ) );
	if( s_xinputGetState( s_xinputSlot, &st ) != 0 )
	{
		fprintf( stderr, "Warpzone: gamepad disconnected\n" );
		s_xinputSlot = -1;
		return FALSE;
	}
	extern HWND ApplicationHWnd;
	out.connected = TRUE;
	if( GetForegroundWindow() != ApplicationHWnd && !WarpzoneSplit::active() )
		return TRUE;	// connected, but the game is in the background: no input (split screen: every window plays)
	for( Int b = 0; b < GamepadState::BUTTON_COUNT; ++b )
		if( st.Gamepad.wButtons & XI_BUTTONS[ b ] )
			out.buttons |= 1u << b;
	out.lx = st.Gamepad.sThumbLX / 32767.0f;
	out.ly = -st.Gamepad.sThumbLY / 32767.0f;
	out.rx = st.Gamepad.sThumbRX / 32767.0f;
	out.ry = -st.Gamepad.sThumbRY / 32767.0f;
	out.lt = st.Gamepad.bLeftTrigger / 255.0f;
	out.rt = st.Gamepad.bRightTrigger / 255.0f;
	return TRUE;
#else
	if( scripted )
	{
		out = script;
		return TRUE;
	}
	return FALSE;
#endif
}

//-------------------------------------------------------------------------------------------------
Bool Gamepad::inMenus() const
{
	if( TheShell && TheShell->isShellActive() )
		return TRUE;
	return !(TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame());
}

//-------------------------------------------------------------------------------------------------
void Gamepad::mouseMove( Int x, Int y )
{
	MouseIO io;
	memset( &io, 0, sizeof( io ) );
	io.pos.x = x;
	io.pos.y = y;
	io.time = timeGetTime();
	TheMouse->injectEvent( io );
	// split screen: one OS pointer for all windows; each window draws its own cursor
	if( !WarpzoneSplit::active() )
		TheMouse->warpOsPointer( x, y );
}

//-------------------------------------------------------------------------------------------------
Int Gamepad::connectedCount()
{
	Int n = 0;
#ifdef SAGE_USE_SDL3
	if( !s_sdlReady )
		return 0;	// polled from the first update on
	int count = 0;
	SDL_JoystickID *ids = SDL_GetGamepads( &count );
	n = count;
	SDL_free( ids );
#elif defined(_WIN32)
	if( !s_xinputGetState )
		return 0;
	XiState st;
	for( Int i = 0; i < 4; ++i )
		if( s_xinputGetState( i, &st ) == 0 )
			++n;
#endif
	return n;
}

//-------------------------------------------------------------------------------------------------
/** which: 0 left, 1 right */
//-------------------------------------------------------------------------------------------------
void Gamepad::mouseButton( Int which, Bool down )
{
	const ICoord2D pos = TheMouse->getMouseStatus()->pos;
	MouseIO io;
	memset( &io, 0, sizeof( io ) );
	io.pos = pos;
	io.time = timeGetTime();
	MouseButtonState st = down ? MBS_Down : MBS_Up;
	if( which == 0 && down )
	{
		if( io.time - m_lastADown < DOUBLE_CLICK_MS && abs( pos.x - m_lastAX ) < 8 && abs( pos.y - m_lastAY ) < 8 )
		{
			st = MBS_DoubleClick;
			m_lastADown = 0;
		}
		else
		{
			m_lastADown = io.time;
		}
		m_lastAX = pos.x;
		m_lastAY = pos.y;
	}
	if( which == 0 )
		io.leftState = st;
	else
		io.rightState = st;
	TheMouse->injectEvent( io );
	if( m_log )
		fprintf( stderr, "Warpzone: pad %s %s at %d,%d\n", which == 0 ? "left" : "right", down ? "down" : "up", pos.x, pos.y );
}

//-------------------------------------------------------------------------------------------------
void Gamepad::mouseWheel( Int clicks )
{
	MouseIO io;
	memset( &io, 0, sizeof( io ) );
	io.pos = TheMouse->getMouseStatus()->pos;
	io.time = timeGetTime();
	io.wheelPos = clicks * MOUSE_WHEEL_DELTA;
	TheMouse->injectEvent( io );
}

//-------------------------------------------------------------------------------------------------
void Gamepad::key( UnsignedByte k, Bool down )
{
	if( TheKeyboard )
		TheKeyboard->injectKey( k, down );
	if( m_log )
		fprintf( stderr, "Warpzone: pad key %d %s\n", (Int)k, down ? "down" : "up" );
}

//-------------------------------------------------------------------------------------------------
void Gamepad::meta( Int type )
{
	if( TheMessageStream )
		TheMessageStream->appendMessage( (GameMessage::Type)type );
	if( m_log )
		fprintf( stderr, "Warpzone: pad command %d\n", type );
}

//-------------------------------------------------------------------------------------------------
/** Centres of the command bar's visible buttons (build, upgrade, ability) in reading order. */
//-------------------------------------------------------------------------------------------------
static Int commandButtonCenters( ICoord2D *out, Int max )
{
	if( !TheWindowManager || !TheNameKeyGenerator )
		return 0;
	Int n = 0;
	for( Int i = 1; i <= 18 && n < max; ++i )
	{
		AsciiString name;
		name.format( "ControlBar.wnd:ButtonCommand%02d", i );
		GameWindow *w = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( name ) );
		if( !w )
			continue;
		Bool hidden = FALSE;
		for( GameWindow *p = w; p; p = p->winGetParent() )
			if( p->winIsHidden() ) { hidden = TRUE; break; }
		if( hidden )
			continue;
		Int x, y, wd, ht;
		w->winGetScreenPosition( &x, &y );
		w->winGetSize( &wd, &ht );
		out[ n ].x = x + wd / 2;
		out[ n ].y = y + ht / 2;
		++n;
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
/** Top edge of the control bar on screen, or -1 if it is not shown. */
//-------------------------------------------------------------------------------------------------
static Int controlBarTop()
{
	if( !TheWindowManager || !TheNameKeyGenerator )
		return -1;
	GameWindow *w = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ControlBarParent" ) );
	if( !w || w->winIsHidden() )
		return -1;
	Int x, y;
	w->winGetScreenPosition( &x, &y );
	return y;
}

//-------------------------------------------------------------------------------------------------
Bool Gamepad::pollButtonReleased()
{
	if( TheGlobalData && TheGlobalData->m_headless )
		return FALSE;
	GamepadState st;
	if( !pollDevice( st ) )
		return FALSE;
	const UnsignedInt releasedButtons = m_state.buttons & ~st.buttons;
	if( releasedButtons & (1u << GamepadState::A) )
		mouseButton( 0, FALSE );	// its down went out before the video started
	m_prev = m_state;
	m_state = st;
	return releasedButtons != 0;
}

//-------------------------------------------------------------------------------------------------
void Gamepad::update()
{
	if( !TheMouse || !TheDisplay || (TheGlobalData && TheGlobalData->m_headless) )
		return;

	const UnsignedInt now = timeGetTime();
	Real dt = m_lastTime ? (now - m_lastTime) / 1000.0f : 0.0f;
	if( dt > 0.1f )
		dt = 0.1f;
	if( m_script )
		m_scriptFrame += m_lastTime ? (now - m_lastTime) : 0;
	m_lastTime = now;

	m_prev = m_state;
	GamepadState st;
	if( !pollDevice( st ) )
		memset( &st, 0, sizeof( st ) );
	m_state = st;

	if( m_state.connected != m_prev.connected )
		m_legendBuilt = FALSE;
	if( !m_state.connected )
	{
		// release whatever was held when the pad went away
		if( m_prev.buttons & (1u << GamepadState::A) ) mouseButton( 0, FALSE );
		if( m_prev.buttons & (1u << GamepadState::LB) ) key( KEY_LCTRL, FALSE );
		if( m_prev.buttons & (1u << GamepadState::RB) ) key( KEY_LSHIFT, FALSE );
		return;
	}

	const Bool menus = inMenus();
	const Int width = TheDisplay->getWidth();

	// any button skips an intro video or a full-screen movie: A, B, Start and the shoulders already
	// arrive as a click or a key, the others send Esc
	{
		const UnsignedInt releasedButtons = m_prev.buttons & ~m_state.buttons;
		const UnsignedInt sentAsInput = (1u << GamepadState::A) | (1u << GamepadState::B) | (1u << GamepadState::START)
			| (1u << GamepadState::LB) | (1u << GamepadState::RB);
		if( (releasedButtons & ~sentAsInput) && TheGameClient
			&& (TheGameClient->isIntroPlaying() || TheDisplay->isMoviePlaying()) )
		{
			key( KEY_ESC, TRUE );
			key( KEY_ESC, FALSE );
		}
	}
	const Int height = TheDisplay->getHeight();

	// left stick: cursor, quadratic response, a full sweep across the screen height in ~1 s
	Real lx = deadzone( m_state.lx, STICK_DEADZONE );
	Real ly = deadzone( m_state.ly, STICK_DEADZONE );
	if( lx != 0.0f || ly != 0.0f )
	{
		const Real mag = sqrtf( lx * lx + ly * ly );
		const Real speed = height * 1.1f * (mag > 1.0f ? 1.0f : mag);
		m_subX += lx * speed * dt;
		m_subY += ly * speed * dt;
		const Int dx = (Int)m_subX;
		const Int dy = (Int)m_subY;
		m_subX -= dx;
		m_subY -= dy;
		if( dx != 0 || dy != 0 )
		{
			const ICoord2D pos = TheMouse->getMouseStatus()->pos;
			Int x = pos.x + dx;
			Int y = pos.y + dy;
			if( x < 0 ) x = 0;
			if( y < 0 ) y = 0;
			if( x >= width ) x = width - 1;
			if( y >= height ) y = height - 1;
			mouseMove( x, y );
			m_onCommandBar = FALSE;
		}
	}

	// A: left button (held = box selection / drag), B: right button (menus: Esc, back)
	if( pressed( GamepadState::A ) ) mouseButton( 0, TRUE );
	if( released( GamepadState::A ) ) mouseButton( 0, FALSE );
	if( menus )
	{
		if( pressed( GamepadState::B ) ) key( KEY_ESC, TRUE );
		if( released( GamepadState::B ) ) key( KEY_ESC, FALSE );
	}
	else
	{
		if( pressed( GamepadState::B ) ) mouseButton( 1, TRUE );
		if( released( GamepadState::B ) ) mouseButton( 1, FALSE );
	}

	// shoulders: Ctrl / Shift held
	if( pressed( GamepadState::LB ) ) key( KEY_LCTRL, TRUE );
	if( released( GamepadState::LB ) ) key( KEY_LCTRL, FALSE );
	if( pressed( GamepadState::RB ) ) key( KEY_LSHIFT, TRUE );
	if( released( GamepadState::RB ) ) key( KEY_LSHIFT, FALSE );

	// Start: Esc (game menu, skip a video)
	if( pressed( GamepadState::START ) ) key( KEY_ESC, TRUE );
	if( released( GamepadState::START ) ) key( KEY_ESC, FALSE );

	// View: legend on/off
	if( pressed( GamepadState::BACK ) )
		m_legendVisible = !m_legendVisible;

	// triggers and right stick: zoom / scroll lists
	Real wheel = 0.0f;
	if( m_state.rt > 0.15f ) wheel += m_state.rt;
	if( m_state.lt > 0.15f ) wheel -= m_state.lt;
	Real ry = deadzone( m_state.ry, 0.25f );
	if( menus )
		wheel -= ry;
	if( wheel != 0.0f )
	{
		m_wheelAccum += wheel * 8.0f * dt;	// up to 8 wheel clicks per second
		const Int clicks = (Int)m_wheelAccum;
		if( clicks != 0 )
		{
			m_wheelAccum -= clicks;
			mouseWheel( clicks );
		}
	}
	else
	{
		m_wheelAccum = 0.0f;
	}

	if( menus )
		return;

	// in a game ----------------------------------------------------------------------------------

	// right stick: scroll the map like the keyboard scroll does
	Real rx = deadzone( m_state.rx, 0.25f );
	if( (rx != 0.0f || ry != 0.0f) && TheTacticalView && TheFramePacer )
	{
		const Real fpsRatio = TheFramePacer->getBaseOverUpdateFpsRatio();
		const Real amount = fpsRatio * 200.0f * TheGlobalData->m_keyboardScrollFactor;
		Coord2D offset;
		offset.x = rx * fabsf( rx ) * amount * TheGlobalData->m_horizontalScrollSpeedFactor;
		offset.y = ry * fabsf( ry ) * amount * TheGlobalData->m_verticalScrollSpeedFactor;
		TheTacticalView->userScrollBy( &offset );
	}

	// X: whole army
	if( pressed( GamepadState::X ) )
		meta( GameMessage::MSG_META_SELECT_ALL );

	// Y: cursor to the command bar's first button and back
	ICoord2D buttons[ 18 ];
	const Bool wantButtons = pressed( GamepadState::Y ) || ((m_state.buttons & ~m_prev.buttons) & ((1u << GamepadState::DUP) | (1u << GamepadState::DDOWN) | (1u << GamepadState::DLEFT) | (1u << GamepadState::DRIGHT)));
	const Int buttonCount = wantButtons ? commandButtonCenters( buttons, 18 ) : 0;
	if( pressed( GamepadState::Y ) )
	{
		const ICoord2D pos = TheMouse->getMouseStatus()->pos;
		if( m_onCommandBar )
		{
			mouseMove( m_savedX, m_savedY );
			m_onCommandBar = FALSE;
		}
		else
		{
			m_savedX = pos.x;
			m_savedY = pos.y;
			if( buttonCount > 0 )
				mouseMove( buttons[ 0 ].x, buttons[ 0 ].y );
			else
				mouseMove( width / 2, height * 87 / 100 );
			m_onCommandBar = TRUE;
		}
	}

	// A on a command button that starts a building placement or wants a target: back to the map spot
	if( released( GamepadState::A ) && m_onCommandBar )
		m_returnCheck = 3;
	if( m_returnCheck > 0 )
	{
		--m_returnCheck;
		if( m_onCommandBar && TheInGameUI && (TheInGameUI->getPendingPlaceType() || TheInGameUI->getGUICommand()) )
		{
			mouseMove( m_savedX, m_savedY );
			m_onCommandBar = FALSE;
			m_returnCheck = 0;
		}
	}

	// D-pad: on the command bar it hops between the buttons; elsewhere control groups 1-4 (LB: assign)
	const Int dpad[ 4 ] = { GamepadState::DUP, GamepadState::DRIGHT, GamepadState::DDOWN, GamepadState::DLEFT };
	const Int dirX[ 4 ] = { 0, 1, 0, -1 };
	const Int dirY[ 4 ] = { -1, 0, 1, 0 };
	for( Int i = 0; i < 4; ++i )
	{
		if( !pressed( dpad[ i ] ) )
			continue;
		if( m_onCommandBar && buttonCount > 0 )
		{
			// nearest button in that direction (distance along it counts, sideways counts double)
			const ICoord2D pos = TheMouse->getMouseStatus()->pos;
			Int best = -1, bestScore = 0;
			for( Int b = 0; b < buttonCount; ++b )
			{
				const Int dx = buttons[ b ].x - pos.x;
				const Int dy = buttons[ b ].y - pos.y;
				const Int along = dx * dirX[ i ] + dy * dirY[ i ];
				if( along <= 4 )
					continue;
				const Int side = abs( dx * dirY[ i ] ) + abs( dy * dirX[ i ] );
				const Int score = along + side * 2;
				if( best < 0 || score < bestScore ) { best = b; bestScore = score; }
			}
			if( best >= 0 )
				mouseMove( buttons[ best ].x, buttons[ best ].y );
			continue;
		}
		const Int base = held( GamepadState::LB ) ? GameMessage::MSG_META_CREATE_TEAM0 : GameMessage::MSG_META_SELECT_TEAM0;
		meta( base + 1 + i );
	}

	if( pressed( GamepadState::LSTICK ) )
		meta( GameMessage::MSG_META_SELECT_NEXT_IDLE_WORKER );
	if( pressed( GamepadState::RSTICK ) )
		meta( GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT );
}

//-------------------------------------------------------------------------------------------------
// Legend
//-------------------------------------------------------------------------------------------------
namespace
{
struct LegendEntry { const char *glyph; Int kind; const char *key; const wchar_t *label; };
// kind: 0 A, 1 B, 2 X, 3 Y (round, Xbox colours), 4 bumper/trigger/stick (pill)
// key: the label in Core/GameEngine/i18n/<lang>.ftl (WarpzoneText), label: its English text
const LegendEntry LEGEND_GAME[] =
{
	{ "A", 0, "cnc-pad-select", L"Select / order" }, { "B", 1, "cnc-pad-cancel", L"Cancel" }, { "X", 2, "cnc-pad-army", L"Army" }, { "Y", 3, "cnc-pad-command-bar", L"Command bar" },
	{ "LB", 4, "cnc-pad-force-fire", L"Force fire" }, { "RB", 4, "cnc-pad-queue", L"Add / queue" }, { "LT RT", 4, "cnc-pad-zoom", L"Zoom" }, { "D-pad", 4, "cnc-pad-groups", L"Groups (LB: assign) / bar buttons" },
	{ "L3", 4, "cnc-pad-idle-worker", L"Idle worker" }, { "R3", 4, "cnc-pad-last-event", L"Last event" }, { "Start", 4, "cnc-pad-menu", L"Menu" }, { "View", 4, "cnc-pad-hide", L"Hide" },
};
const LegendEntry LEGEND_MENU[] =
{
	{ "A", 0, "cnc-pad-click", L"Click" }, { "B", 1, "cnc-pad-back", L"Back" }, { "R-stick", 4, "cnc-pad-scroll", L"Scroll" }, { "Start", 4, "cnc-pad-skip", L"Skip / Esc" }, { "View", 4, "cnc-pad-hide", L"Hide" },
};

void fillCircle( Int cx, Int cy, Int r, Color c )
{
	for( Int dy = -r; dy <= r; ++dy )
	{
		const Int half = (Int)sqrtf( (Real)(r * r - dy * dy) );
		TheDisplay->drawFillRect( cx - half, cy + dy, half * 2 + 1, 1, c );
	}
}
}

//-------------------------------------------------------------------------------------------------
void Gamepad::drawLegend()
{
	if( !m_state.connected || !m_legendVisible || !TheDisplay || !TheDisplayStringManager || !TheFontLibrary )
		return;

	const Bool menus = inMenus();
	const Int height = TheDisplay->getHeight();
	if( !m_legendBuilt || menus != m_legendForMenus || height != m_legendHeight )
	{
		for( Int i = 0; i < MAX_LEGEND; ++i )
		{
			if( m_glyphText[ i ] ) TheDisplayStringManager->freeDisplayString( m_glyphText[ i ] );
			if( m_labelText[ i ] ) TheDisplayStringManager->freeDisplayString( m_labelText[ i ] );
			m_glyphText[ i ] = m_labelText[ i ] = nullptr;
		}
		const LegendEntry *entries = menus ? LEGEND_MENU : LEGEND_GAME;
		m_legendCount = menus ? (Int)(sizeof( LEGEND_MENU ) / sizeof( LEGEND_MENU[ 0 ] )) : (Int)(sizeof( LEGEND_GAME ) / sizeof( LEGEND_GAME[ 0 ] ));
		Int pt = height / 60;
		if( pt < 9 ) pt = 9;
		GameFont *font = TheFontLibrary->getFont( "Arial", pt, FALSE );
		GameFont *bold = TheFontLibrary->getFont( "Arial", pt, TRUE );
		for( Int i = 0; i < m_legendCount; ++i )
		{
			UnicodeString s;
			m_glyphText[ i ] = TheDisplayStringManager->newDisplayString();
			s.translate( entries[ i ].glyph );
			m_glyphText[ i ]->setFont( bold );
			m_glyphText[ i ]->setText( s );
			m_labelText[ i ] = TheDisplayStringManager->newDisplayString();
			s = WarpzoneText::get( entries[ i ].key, entries[ i ].label );
			m_labelText[ i ]->setFont( font );
			m_labelText[ i ]->setText( s );
		}
		m_legendForMenus = menus;
		m_legendHeight = height;
		m_legendBuilt = TRUE;
	}

	const LegendEntry *entries = menus ? LEGEND_MENU : LEGEND_GAME;
	const Int r = height / 75 > 6 ? height / 75 : 6;		// glyph radius
	const Int gap = r;
	const Int rowH = r * 2 + 4;

	// measure, wrap into rows no wider than the screen
	const Int width = TheDisplay->getWidth();
	Int itemW[ MAX_LEGEND ];
	for( Int i = 0; i < m_legendCount; ++i )
	{
		const Int gw = entries[ i ].kind < 4 ? r * 2 : m_glyphText[ i ]->getWidth() + r;
		itemW[ i ] = gw + 4 + m_labelText[ i ]->getWidth() + gap * 2;
	}
	Int rows = 0;
	for( Int start = 0; start < m_legendCount; ++rows )
	{
		Int w = 0, end = start;
		while( end < m_legendCount && (w + itemW[ end ] < width - 16 || end == start) )
			w += itemW[ end++ ];
		start = end;
	}
	Int rowStart = 0;
	Int y = 4;
	const Int barTop = menus ? -1 : controlBarTop();
	if( barTop > rows * (rowH + 2) )
		y = barTop - rows * (rowH + 2) - 2;	// in a game: just above the control bar, clear of the messages
	const Color bg = GameMakeColor( 0, 0, 0, 150 );
	const Color white = GameMakeColor( 255, 255, 255, 255 );
	const Color shadow = GameMakeColor( 0, 0, 0, 255 );
	const Color glyphColors[ 5 ] =
	{
		GameMakeColor( 92, 184, 58, 255 ),	// A green
		GameMakeColor( 222, 56, 46, 255 ),	// B red
		GameMakeColor( 44, 120, 222, 255 ),	// X blue
		GameMakeColor( 240, 190, 40, 255 ),	// Y yellow
		GameMakeColor( 70, 70, 70, 255 ),	// others: dark grey pill
	};
	while( rowStart < m_legendCount )
	{
		Int rowW = 0;
		Int rowEnd = rowStart;
		while( rowEnd < m_legendCount && (rowW + itemW[ rowEnd ] < width - 16 || rowEnd == rowStart) )
			rowW += itemW[ rowEnd++ ];
		Int x = (width - rowW) / 2;
		TheDisplay->drawFillRect( x - 4, y, rowW + 8, rowH, bg );
		for( Int i = rowStart; i < rowEnd; ++i )
		{
			const LegendEntry &e = entries[ i ];
			const Int cy = y + rowH / 2;
			Int gx = x + gap;
			Int gw;
			Int tw, th;
			m_glyphText[ i ]->getSize( &tw, &th );
			if( e.kind < 4 )
			{
				gw = r * 2;
				fillCircle( gx + r, cy, r, glyphColors[ e.kind ] );
				m_glyphText[ i ]->draw( gx + r - tw / 2, cy - th / 2, e.kind == 3 ? shadow : white, 0, 0, 0 );
			}
			else
			{
				gw = tw + r;
				const Int half = r / 2;
				fillCircle( gx + half, cy, half + 1, glyphColors[ 4 ] );
				fillCircle( gx + gw - half, cy, half + 1, glyphColors[ 4 ] );
				TheDisplay->drawFillRect( gx + half, cy - half - 1, gw - half * 2, half * 2 + 3, glyphColors[ 4 ] );
				m_glyphText[ i ]->draw( gx + r / 2, cy - th / 2, white, 0, 0, 0 );
			}
			Int lw, lh;
			m_labelText[ i ]->getSize( &lw, &lh );
			m_labelText[ i ]->draw( gx + gw + 4, cy - lh / 2, white, shadow );
			x += itemW[ i ];
		}
		y += rowH + 2;
		rowStart = rowEnd;
	}
}
