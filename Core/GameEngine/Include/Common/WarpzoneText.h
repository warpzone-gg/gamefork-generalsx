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

// Warpzone: our own UI text (split screen, warp menu, controller legend, Warpzone lobby, ...) in
// the player's language. The catalogs are Core/GameEngine/i18n/<lang>.ftl (Fluent), built into
// the game; libwarpzone picks the language (the launcher's setting, then the system's, then
// English) and falls back to English key by key. The game's own text is not here: it comes from
// the player's localized game files (generals.csf) as always.
// Without libwarpzone (the base game Generals) the English text at the call site is used.

#pragma once

#include "Common/UnicodeString.h"

namespace WarpzoneText
{
	struct Arg
	{
		Arg(const char *n, const UnicodeString &v) : name(n), text(v), isNumber(false), number(0) {}
		Arg(const char *n, const WideChar *v) : name(n), text(v), isNumber(false), number(0) {}
		Arg(const char *n, Int v) : name(n), isNumber(true), number(v) {}
		const char *name;
		UnicodeString text;
		bool isNumber;
		Int number;
	};

	// The text of key in the player's language. english is the en.ftl text (with { $name }
	// placeables), used when the catalog has no such key or the build has no libwarpzone.
	UnicodeString get(const char *key, const WideChar *english);
	UnicodeString get(const char *key, const WideChar *english, const Arg &a);
	UnicodeString get(const char *key, const WideChar *english, const Arg &a, const Arg &b);

	// The language shown ("en", "de", "fr", "es", "zh-Hans", "ru"), "en" without libwarpzone.
	const char *language();
}
