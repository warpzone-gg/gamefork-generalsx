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

// TouchTeams.h /////////////////////////////////////////////////////////////////////////////////
// Warpzone: control-group buttons on the left edge for touch screens (2026-11-29). One
// empty button at first; a tap on an empty button makes the selection its group, a tap on a
// filled one selects that group (twice: jump to it), a long press refills it. Each filled
// group adds the next empty button, up to five (the keyboard's groups 1-5).
// On Android always; elsewhere with WARPZONE_TOUCH_UI=1 (tests).
/////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

namespace TouchTeams
{
	void update();	///< once per client frame: show, place and refresh the buttons
}
