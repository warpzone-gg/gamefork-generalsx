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

// Warpzone: headless AI-vs-AI bot matches (see Common/BotMatch.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/BotMatch.h"

#include <cstdio>
#include <string>
#include <vector>

#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/RandomValue.h"
#include "Common/ScoreKeeper.h"
#include "GameClient/GameClient.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"

Bool BotMatch::s_active = FALSE;
AsciiString BotMatch::s_map;
AsciiString BotMatch::s_players;
AsciiString BotMatch::s_out;
AsciiString BotMatch::s_replay;
Int BotMatch::s_seed = -1;
Int BotMatch::s_minutes = 45;
Int BotMatch::s_cash = 0;

void BotMatch::setMap(const char *map)
{
	s_map = map;
	s_active = TRUE;
}

namespace
{
struct BotSpec
{
	SlotState state;
	std::string difficulty;
	std::string faction;		// as asked
	Int templateIndex;
	Int team;
};

std::string lower(std::string s)
{
	for (size_t i = 0; i < s.size(); ++i)
		if (s[i] >= 'A' && s[i] <= 'Z')
			s[i] = s[i] - 'A' + 'a';
	return s;
}

std::string jsonString(const std::string &s)
{
	std::string r = "\"";
	for (size_t i = 0; i < s.size(); ++i)
	{
		const char c = s[i];
		if (c == '"' || c == '\\') { r += '\\'; r += c; }
		else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); r += b; }
		else r += c;
	}
	return r + "\"";
}

Int findTemplate(const std::string &asked)
{
	std::string name = lower(asked);
	if (name.empty() || name == "random")
		return PLAYERTEMPLATE_RANDOM;
	if (name == "usa" || name == "us")
		name = "america";
	if (name.compare(0, 7, "faction") != 0)
		name = "faction" + name;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (pt && lower(pt->getName().str()) == name && !pt->getStartingBuilding().isEmpty())
			return i;
	}
	return PLAYERTEMPLATE_MIN - 1;	// unknown
}

Bool parsePlayers(const std::string &spec, std::vector<BotSpec> &out)
{
	size_t pos = 0;
	while (pos <= spec.size())
	{
		size_t comma = spec.find(',', pos);
		if (comma == std::string::npos)
			comma = spec.size();
		std::string item = spec.substr(pos, comma - pos);
		pos = comma + 1;
		if (item.empty())
			continue;
		BotSpec b;
		b.team = -1;
		size_t at = item.find('@');
		if (at != std::string::npos)
		{
			b.team = atoi(item.c_str() + at + 1) - 1;	// @1 = the first team
			item = item.substr(0, at);
		}
		size_t colon = item.find(':');
		b.difficulty = lower(item.substr(0, colon));
		b.faction = colon == std::string::npos ? "random" : item.substr(colon + 1);
		if (b.difficulty == "easy") b.state = SLOT_EASY_AI;
		else if (b.difficulty == "medium" || b.difficulty == "normal") { b.state = SLOT_MED_AI; b.difficulty = "medium"; }
		else if (b.difficulty == "hard" || b.difficulty == "brutal") { b.state = SLOT_BRUTAL_AI; b.difficulty = "hard"; }
		else
		{
			printf("botMatch: unknown difficulty '%s' (easy, medium, hard)\n", b.difficulty.c_str());
			return FALSE;
		}
		b.templateIndex = findTemplate(b.faction);
		if (b.templateIndex < PLAYERTEMPLATE_MIN)
		{
			printf("botMatch: unknown faction '%s'; known:", b.faction.c_str());
			for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			{
				const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(i);
				if (pt && !pt->getStartingBuilding().isEmpty())
					printf(" %s", pt->getName().str());
			}
			printf("\n");
			return FALSE;
		}
		out.push_back(b);
	}
	return TRUE;
}

void drainMessageStream()
{
	// Nothing reads TheMessageStream without a client update; the logic's CRC messages would pile up.
	while (GameMessage *m = TheMessageStream->getFirstMessage())
		deleteInstance(m);
}
} // namespace

int BotMatch::run()
{
	setvbuf(stdout, nullptr, _IONBF, 0);	// the engine leaves through _exit: unbuffered, so nothing is lost (MSVC rejects _IOLBF with size 0)
	std::vector<BotSpec> bots;
	if (!parsePlayers(s_players.str(), bots) || bots.size() < 2 || bots.size() > MAX_SLOTS - 1)
	{
		printf("botMatch: -botPlayers needs 2..%d players like hard:FactionAmerica,easy:random\n", MAX_SLOTS - 1);
		return 1;
	}

	TheMapCache->updateCache();
	const MapMetaData *md = TheMapCache->findMap(s_map);
	if (md == nullptr || !md->m_isMultiplayer)
	{
		printf("botMatch: map '%s' not found; multiplayer maps:\n", s_map.str());
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
			if (it->second.m_isMultiplayer)
				printf("  %d  %s\n", it->second.m_numPlayers, it->first.str());
		return 1;
	}
	if ((Int)bots.size() > md->m_numPlayers)
	{
		printf("botMatch: %s has room for %d players, not %d\n", s_map.str(), md->m_numPlayers, (int)bots.size());
		return 1;
	}
	const Int seed = s_seed >= 0 ? s_seed : (Int)GetTickCount();

	// the same set-up as the skirmish menu, with the local player as observer in slot 0
	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->setLocalIP(TheSkirmishGameInfo->getSlot(0)->getIP());
	TheSkirmishGameInfo->enterGame();

	GameSlot observer;
	observer.setState(SLOT_PLAYER, UnicodeString(L"BotMatch"));
	observer.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
	observer.setColor(-1);
	observer.setStartPos(-1);
	observer.setTeamNumber(-1);
	TheSkirmishGameInfo->setSlot(0, observer);
	for (size_t i = 0; i < bots.size(); ++i)
	{
		GameSlot s;
		s.setState(bots[i].state);
		s.setPlayerTemplate(bots[i].templateIndex);
		s.setColor((Int)i < TheMultiplayerSettings->getNumColors() ? (Int)i : -1);
		s.setStartPos(-1);
		s.setTeamNumber(bots[i].team);
		TheSkirmishGameInfo->setSlot((Int)i + 1, s);
	}
	TheSkirmishGameInfo->setMap(md->m_fileName);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	TheSkirmishGameInfo->setSeed(seed);
	if (s_cash > 0)
	{
		Money cash;
		cash.deposit(s_cash, FALSE, FALSE);
		TheSkirmishGameInfo->setStartingCash(cash);
	}
	else
		TheSkirmishGameInfo->setStartingCash(TheMultiplayerSettings->getDefaultStartingMoney());
	TheWritableGlobalData->m_mapName = md->m_fileName;
	TheSkirmishGameInfo->startGame(0);

	InitRandom(seed);
	GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	TheCommandList->appendMessage(msg);

	printf("botMatch: %s seed %d,", md->m_fileName.str(), seed);
	for (size_t i = 0; i < bots.size(); ++i)
		printf(" %s:%s@%d", bots[i].difficulty.c_str(), bots[i].faction.c_str(), bots[i].team + 1);
	printf("\n");
	fflush(stdout);

	const DWORD startMillis = GetTickCount();
	const UnsignedInt maxFrames = (UnsignedInt)s_minutes * 60 * LOGICFRAMES_PER_SECOND;
	Int winnerTeam = -2;		// -2 = undecided
	std::vector<Player *> players(bots.size(), nullptr);
	while (!TheGameEngine->getQuitting())
	{
		TheGameClient->updateHeadless();
		TheGameLogic->UPDATE();
		drainMessageStream();

		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!TheGameLogic->isInGame() || frame < 2 || frame % LOGICFRAMES_PER_SECOND != 0)
			continue;
		for (size_t i = 0; i < bots.size(); ++i)
			if (players[i] == nullptr)
				players[i] = ThePlayerList->getPlayerFromSlotIndex((Int)i + 1);

		// alliances still standing: a team (or a lone player) with one undefeated member
		std::vector<Int> standing;
		for (size_t i = 0; i < bots.size(); ++i)
		{
			if (players[i] == nullptr || TheVictoryConditions->hasSinglePlayerBeenDefeated(players[i]))
				continue;
			const Int key = bots[i].team >= 0 ? bots[i].team : 100 + (Int)i;
			Bool seen = FALSE;
			for (size_t k = 0; k < standing.size(); ++k)
				seen = seen || standing[k] == key;
			if (!seen)
				standing.push_back(key);
		}
		if (standing.size() <= 1)
		{
			winnerTeam = standing.empty() ? -1 : standing[0];
			break;
		}
		if (frame >= maxFrames)
			break;
		if (frame % (5 * 60 * LOGICFRAMES_PER_SECOND) == 0)
		{
			printf("botMatch: game time %u min, real %u s\n", frame / (60 * LOGICFRAMES_PER_SECOND), (unsigned)((GetTickCount() - startMillis) / 1000));
			fflush(stdout);
		}
	}

	const UnsignedInt frames = TheGameLogic->getFrame();
	const UnsignedInt realMillis = GetTickCount() - startMillis;
	const Bool decided = winnerTeam != -2;

	std::string json = "{\"map\":" + jsonString(md->m_fileName.str());
	char buf[256];
	snprintf(buf, sizeof(buf), ",\"seed\":%d,\"frames\":%u,\"gameSeconds\":%u,\"realMillis\":%u,\"decided\":%s,\"winner\":",
		seed, frames, frames / LOGICFRAMES_PER_SECOND, (unsigned)realMillis, decided ? "true" : "false");
	json += buf;
	if (!decided || winnerTeam == -1)
		json += "null";
	else if (winnerTeam >= 100)
	{
		snprintf(buf, sizeof(buf), "{\"player\":%d}", winnerTeam - 100);
		json += buf;
	}
	else
	{
		snprintf(buf, sizeof(buf), "{\"team\":%d}", winnerTeam + 1);
		json += buf;
	}
	json += ",\"players\":[";
	for (size_t i = 0; i < bots.size(); ++i)
	{
		Player *p = players[i];
		const Bool defeated = p == nullptr || TheVictoryConditions->hasSinglePlayerBeenDefeated(p);
		std::string side = p && p->getPlayerTemplate() ? p->getPlayerTemplate()->getName().str() : bots[i].faction;
		ScoreKeeper *sk = p ? p->getScoreKeeper() : nullptr;
		if (i)
			json += ",";
		json += "{\"difficulty\":" + jsonString(bots[i].difficulty) + ",\"faction\":" + jsonString(side);
		snprintf(buf, sizeof(buf), ",\"team\":%d,\"defeated\":%s,\"unitsBuilt\":%d,\"unitsDestroyed\":%d,\"buildingsDestroyed\":%d,\"moneyEarned\":%d,\"score\":%d}",
			bots[i].team + 1, defeated ? "true" : "false",
			sk ? sk->getTotalUnitsBuilt() : 0, sk ? sk->getTotalUnitsDestroyed() : 0,
			sk ? sk->getTotalBuildingsDestroyed() : 0, sk ? sk->getTotalMoneyEarned() : 0,
			sk ? sk->calculateScore() : 0);
		json += buf;
	}
	json += "]}";
	printf("%s\n", json.c_str());
	fflush(stdout);
	if (s_out.isNotEmpty())
	{
		FILE *f = fopen(s_out.str(), "w");
		if (f)
		{
			fprintf(f, "%s\n", json.c_str());
			fclose(f);
		}
		else
			printf("botMatch: cannot write %s\n", s_out.str());
	}

	// end the game through the command list, as quitting does: the recorder writes the
	// end marker into the replay and stops recording
	if (TheGameLogic->isInGame())
	{
		TheCommandList->appendMessage(newInstance(GameMessage)(GameMessage::MSG_CLEAR_GAME_DATA));
		for (Int i = 0; i < 4 && TheGameLogic->isInGame(); ++i)
		{
			TheGameLogic->UPDATE();
			drainMessageStream();
		}
		if (TheGameLogic->isInGame())
			TheGameLogic->clearGameData();
	}
	if (s_replay.isNotEmpty())
	{
		// the match's replay (watchable in the game's Load Replay menu, or re-simulated with -replay)
		AsciiString from = TheRecorder->getReplayDir();
		from.concat(TheRecorder->getLastReplayFileName());
		from.concat(TheRecorder->getReplayExtention());
		FILE *in = fopen(from.str(), "rb");
		FILE *out = in ? fopen(s_replay.str(), "wb") : nullptr;
		if (in && out)
		{
			char chunk[65536];
			size_t n;
			while ((n = fread(chunk, 1, sizeof(chunk), in)) > 0)
				fwrite(chunk, 1, n, out);
		}
		else
			printf("botMatch: cannot copy the replay %s to %s\n", from.str(), s_replay.str());
		if (in) fclose(in);
		if (out) fclose(out);
	}
	return decided ? 0 : 2;
}
