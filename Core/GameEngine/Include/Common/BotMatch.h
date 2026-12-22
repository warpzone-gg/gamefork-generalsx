/*
**	Command & Conquer Generals Zero Hour(tm)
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

// Warpzone: AI-vs-AI bot matches, run without graphics as fast as the CPU allows.
//   GeneralsXZH -headless -botMatch "maps\tournament desert\tournament desert.map"
//     -botPlayers "hard:FactionAmerica,easy:random" [-botSeed 7] [-botMinutes 45]
//     [-botOut result.json] [-botCash 10000] [-botReplay match.rep]
// A player is <easy|medium|hard>:<faction>[@team]; faction is a PlayerTemplate name
// (FactionAmerica, FactionChinaTankGeneral, ...), a short name (usa, china, gla) or random.
// Without @team every player plays for itself. The local player is an observer.
// The result is one JSON object (stdout and -botOut): winner team, frames, per player
// difficulty, faction, team, defeated, score. Exit code 0 = decided, 2 = time limit
// (draw), 1 = error. scripts/warpzone/bot-ladder.py runs many of them and rates the
// difficulty levels with Elo.

#pragma once

class BotMatch
{
public:
	static Bool isActive() { return s_active; }
	static void setMap(const char *map);
	static void setPlayers(const char *spec) { s_players = spec; }
	static void setSeed(Int seed) { s_seed = seed; }
	static void setMinutes(Int minutes) { s_minutes = minutes; }
	static void setOut(const char *path) { s_out = path; }
	static void setCash(Int cash) { s_cash = cash; }
	static void setReplay(const char *path) { s_replay = path; }

	/// Runs the match after the engine is initialised; returns the process exit code.
	static int run();

private:
	static Bool s_active;
	static AsciiString s_map;
	static AsciiString s_players;
	static AsciiString s_out;
	static AsciiString s_replay;
	static Int s_seed;
	static Int s_minutes;
	static Int s_cash;
};
