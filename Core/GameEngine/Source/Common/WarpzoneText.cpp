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

// Warpzone: our own UI text in six languages, see WarpzoneText.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include <cstdio>
#include <cstring>
#include <string>

#ifdef RTS_HAS_WARPZONE
#include "warpzone.h"
#endif

namespace
{
std::string utf8(const UnicodeString &u)
{
	std::string s;
	for (const WideChar *p = u.str(); p && *p; ++p)
	{
		UnsignedInt c = (UnsignedInt)*p;
		if (c < 0x80) s += (char)c;
		else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
		else { s += (char)(0xE0 | ((c >> 12) & 0x0F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
	}
	return s;
}

UnicodeString wide(const char *s)
{
	UnicodeString u;
	const size_t n = strlen(s);
	size_t i = 0;
	while (i < n)
	{
		UnsignedInt c = (unsigned char)s[i++];
		if (c >= 0xF0 && i + 2 < n) { c = '?'; i += 3; }	// outside the BMP: not in our catalogs
		else if (c >= 0xE0 && i + 1 < n) { c = ((c & 0x0F) << 12) | ((s[i] & 0x3F) << 6) | (s[i + 1] & 0x3F); i += 2; }
		else if (c >= 0xC0 && i < n) { c = ((c & 0x1F) << 6) | (s[i] & 0x3F); i += 1; }
		u.concat((WideChar)c);
	}
	return u;
}

// English fallback: { $name } (any spacing) replaced by the argument.
UnicodeString substitute(const WideChar *english, const WarpzoneText::Arg *args, int count)
{
	UnicodeString out;
	for (const WideChar *p = english; *p; ++p)
	{
		if (*p == L'{')
		{
			const WideChar *q = p + 1;
			while (*q == L' ') ++q;
			if (*q == L'$')
			{
				++q;
				std::string name;
				while (*q && *q != L' ' && *q != L'}') name += (char)*q++;
				while (*q == L' ') ++q;
				if (*q == L'}')
				{
					for (int i = 0; i < count; ++i)
						if (name == args[i].name)
						{
							if (args[i].isNumber)
							{
								UnicodeString n;
								n.format(L"%d", args[i].number);
								out.concat(n);
							}
							else
								out.concat(args[i].text);
						}
					p = q;
					continue;
				}
			}
		}
		out.concat(*p);
	}
	return out;
}

#ifdef RTS_HAS_WARPZONE
#include "WarpzoneTextCatalogs.inl"	// WARPZONE_TEXT_CATALOGS[] = { { "en", "..." }, ... }, generated from i18n/*.ftl

void ensureCatalogs()
{
	static bool done = false;
	if (done)
		return;
	done = true;
	for (const auto &c : WARPZONE_TEXT_CATALOGS)
		if (wz_i18n_add_catalog(c.lang, c.ftl) < 0)
			fprintf(stderr, "[warpzone] i18n: catalog %s has errors\n", c.lang);
}

std::string json(const WarpzoneText::Arg *args, int count)
{
	std::string j = "{";
	for (int i = 0; i < count; ++i)
	{
		if (i) j += ',';
		j += '"'; j += args[i].name; j += "\":";
		if (args[i].isNumber)
			j += std::to_string(args[i].number);
		else
		{
			j += '"';
			for (char ch : utf8(args[i].text))
			{
				if (ch == '"' || ch == '\\') { j += '\\'; j += ch; }
				else if ((unsigned char)ch < 0x20) { char e[8]; snprintf(e, sizeof e, "\\u%04x", (unsigned char)ch); j += e; }
				else j += ch;
			}
			j += '"';
		}
	}
	return j + "}";
}
#endif

UnicodeString lookup(const char *key, const WideChar *english, const WarpzoneText::Arg *args, int count)
{
#ifdef RTS_HAS_WARPZONE
	ensureCatalogs();
	char buf[2048];
	const std::string j = count ? json(args, count) : std::string();
	size_t n = wz_i18n_text(key, count ? j.c_str() : nullptr, buf, sizeof buf);
	if (n > 0 && n < sizeof buf && strcmp(buf, key) != 0)
		return wide(buf);
#else
	(void)key;
#endif
	return substitute(english, args, count);
}
}

namespace WarpzoneText
{
UnicodeString get(const char *key, const WideChar *english)
{
	return lookup(key, english, nullptr, 0);
}

UnicodeString get(const char *key, const WideChar *english, const Arg &a)
{
	return lookup(key, english, &a, 1);
}

UnicodeString get(const char *key, const WideChar *english, const Arg &a, const Arg &b)
{
	const Arg args[2] = { a, b };
	return lookup(key, english, args, 2);
}

const char *language()
{
#ifdef RTS_HAS_WARPZONE
	ensureCatalogs();
	static char lang[32];
	if (wz_i18n_language(lang, sizeof lang) > 0)
		return lang;
#endif
	return "en";
}
}
