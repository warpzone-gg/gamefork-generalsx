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

// Gamepad.h ////////////////////////////////////////////////////////////////////////////////////
// Warpzone: controller support (Xbox layout). The pad drives a virtual mouse cursor plus a few
// keys and meta commands, so every menu and the whole RTS UI work without new UI code.
// Device: SDL3 gamepads (Linux/macOS), XInput (Windows). An on-screen legend with Xbox glyphs
// shows what the buttons do. CNC_PAD_SCRIPT feeds a scripted pad for headless tests.
/////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

class DisplayString;

struct GamepadState
{
	enum Button
	{
		A = 0, B, X, Y, BACK, GUIDE, START, LSTICK, RSTICK, LB, RB, DUP, DDOWN, DLEFT, DRIGHT,
		BUTTON_COUNT
	};
	Bool connected;
	UnsignedInt buttons;		///< bit per Button
	Real lx, ly, rx, ry;		///< -1..1, y down is positive
	Real lt, rt;				///< 0..1
};

class Gamepad
{
public:
	static Gamepad &instance();

	void update();		///< once per client frame, before the keyboard and mouse update
	void drawLegend();	///< on top of the UI, before the mouse cursor
	Bool pollButtonReleased();	///< Warpzone: blocking video loops: was any button released since the last poll?

	Bool isConnected() const { return m_state.connected; }
	static Int connectedCount();	///< controllers connected to this machine (split screen: one window each)

private:
	Gamepad();
	Bool pollDevice( GamepadState &out );
	void runScript( GamepadState &out );
	Bool pressed( Int b ) const { return (m_state.buttons & (1u << b)) && !(m_prev.buttons & (1u << b)); }
	Bool released( Int b ) const { return !(m_state.buttons & (1u << b)) && (m_prev.buttons & (1u << b)); }
	Bool held( Int b ) const { return (m_state.buttons & (1u << b)) != 0; }
	void mouseButton( Int which, Bool down );
	void mouseMove( Int x, Int y );
	void mouseWheel( Int clicks );
	void key( UnsignedByte k, Bool down );
	void meta( Int type );
	Bool inMenus() const;

	GamepadState m_state;
	GamepadState m_prev;
	Bool m_initialized;
	Bool m_legendVisible;
	Real m_subX, m_subY;		///< sub-pixel cursor movement
	Real m_wheelAccum;
	UnsignedInt m_lastTime;
	UnsignedInt m_lastADown;
	Int m_lastAX, m_lastAY;
	Bool m_onCommandBar;
	Int m_savedX, m_savedY;
	Int m_returnCheck;	///< frames left to look for a placement / target mode after A on the command bar
	UnsignedInt m_pollRetry;
	Bool m_log;

	// scripted pad (CNC_PAD_SCRIPT="frame:token,token frame:token ...")
	const char *m_script;
	UnsignedInt m_scriptFrame;
	GamepadState m_scriptState;

	// legend
	Bool m_legendForMenus;
	Int m_legendHeight;
	enum { MAX_LEGEND = 16 };
	DisplayString *m_glyphText[ MAX_LEGEND ];
	DisplayString *m_labelText[ MAX_LEGEND ];
	Int m_legendCount;
	Bool m_legendBuilt;
};
