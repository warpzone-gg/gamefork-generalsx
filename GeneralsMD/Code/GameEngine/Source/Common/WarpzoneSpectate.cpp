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

// WarpzoneSpectate.cpp ///////////////////////////////////////////////////////
// Warpzone: watching an online game. See WarpzoneSpectate.h.
////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include "Common/WarpzoneSpectate.h"

#include "Common/GlobalData.h"
#include "Common/Recorder.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/NetworkInterface.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#ifdef RTS_HAS_WARPZONE
#include "warpzone.h"
#endif

namespace WarpzoneSpectate
{

Bool requested()
{
	const char *v = getenv("WARPZONE_SPECTATE");
	return v != nullptr && v[0] != '\0' && strcmp(v, "0") != 0;
}

#ifndef RTS_HAS_WARPZONE

void launched(void *) {}
Bool onEvent(void *, const void *) { return FALSE; }
void update(void *) {}
Bool watching() { return FALSE; }

#else

static const uint8_t CHANNEL = 9;
static const size_t CHUNK = 1000;			// below WZ_MAX_DATAGRAM with the kind byte
static const int BUDGET = 48;				// datagrams per spectator and frame (~1.4 MB/s at 30 fps)

static void slog(const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	fprintf(stderr, "[warpzone] spectate: %s\n", buf);
	fflush(stderr);
}

static void put32(unsigned char *p, UnsignedInt v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (unsigned char)v; }
static UnsignedInt get32(const unsigned char *p) { return ((UnsignedInt)p[0] << 24) | ((UnsignedInt)p[1] << 16) | ((UnsignedInt)p[2] << 8) | p[3]; }

// ------------------------------------------------------------------------------------------------
// Host: stream the recording to the spectators
// ------------------------------------------------------------------------------------------------

struct Viewer
{
	Bool connected = FALSE;
	UnsignedInt gen = 0;		// recording generation being streamed (0: none yet)
	UnsignedInt sent = 0;		// bytes of it sent
	UnsignedInt marker = 0;		// last frame marker sent
	Bool ended = FALSE;
};

static std::map<wz_peer, Viewer> s_viewers;
static UnsignedInt s_gen = 0;			// counts the matches recorded while hosting
static Bool s_wasRecording = FALSE;
static std::string s_recPath;

static Bool sendKind(wz_client *c, wz_peer peer, unsigned char kind, const unsigned char *data, size_t len)
{
	unsigned char buf[CHUNK + 16];
	buf[0] = kind;
	if (len)
		memcpy(buf + 1, data, len);
	return wz_send(c, peer, CHANNEL, buf, len + 1, 1) == 1;
}

static void hostUpdate(wz_client *c)
{
	const AsciiString path = TheRecorder ? TheRecorder->getRecordingPath() : AsciiString::TheEmptyString;
	const Bool recording = !path.isEmpty() && TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap()
		&& TheRecorder->isMultiplayer();
	if (recording && !s_wasRecording)
	{
		++s_gen;
		s_recPath = path.str();
		slog("streaming match %u (%s) to spectators", s_gen, s_recPath.c_str());
	}
	s_wasRecording = recording;
	if (s_viewers.empty() || s_gen == 0)
		return;

	// Outside the logic update: the file holds exactly the commands of the frames below this one.
	const UnsignedInt frame = TheGameLogic->getFrame();
	FILE *f = fopen(s_recPath.c_str(), "rb");
	if (f == nullptr)
		return;
	fseek(f, 0, SEEK_END);
	const long sizeL = ftell(f);
	const UnsignedInt size = sizeL > 0 ? (UnsignedInt)sizeL : 0;

	for (auto &it : s_viewers)
	{
		Viewer &v = it.second;
		if (!v.connected)
			continue;
		if (v.gen != s_gen)
		{
			if (!recording)
				continue;	// joined after that match: wait for the next one
			if (!sendKind(c, it.first, 'N', nullptr, 0))
				continue;
			v.gen = s_gen;
			v.sent = 0;
			v.marker = 0;
			v.ended = FALSE;
		}
		if (v.ended)
			continue;
		int budget = BUDGET;
		unsigned char buf[CHUNK];
		while (v.sent < size && budget-- > 0)
		{
			const size_t want = (size - v.sent) < CHUNK ? (size - v.sent) : CHUNK;
			fseek(f, (long)v.sent, SEEK_SET);
			const size_t got = fread(buf, 1, want, f);
			if (got == 0 || !sendKind(c, it.first, 'D', buf, got))
				break;
			v.sent += (UnsignedInt)got;
		}
		if (v.sent < size)
			continue;
		if (recording)
		{
			if (frame != v.marker)
			{
				unsigned char m[8];
				put32(m, frame);
				put32(m + 4, size);
				if (sendKind(c, it.first, 'S', m, sizeof(m)))
					v.marker = frame;
			}
		}
		else if (sendKind(c, it.first, 'E', nullptr, 0))
		{
			v.ended = TRUE;
			slog("match %u streamed to a spectator (%u bytes)", s_gen, v.sent);
		}
	}
	fclose(f);
}

// ------------------------------------------------------------------------------------------------
// Spectator: receive the stream and play it
// ------------------------------------------------------------------------------------------------

struct Stream
{
	std::string path;
	FILE *out = nullptr;
	UnsignedInt bytes = 0;
	UnsignedInt safeBytes = 0;
	UnsignedInt safeFrame = 0;
	Bool ended = FALSE;
	Bool active = FALSE;
};

static Bool s_watching = FALSE;
static Bool s_joined = FALSE;
static Stream s_streams[2];
static int s_write = -1;		// stream the host is sending
static int s_play = -1;			// stream being played
static Bool s_played = FALSE;	// a match was shown
static GameWindow *s_box = nullptr;
static Bool s_boxClosed = FALSE;
static UnsignedInt s_boxDelay = 0;

static void closeBox()
{
	if (s_box && TheWindowManager)
		TheWindowManager->winDestroy(s_box);
	s_box = nullptr;
}

static void onBoxOk()
{
	s_box = nullptr;	// the message box destroys itself
	s_boxClosed = TRUE;
}

static void showBox(const wchar_t *text)
{
	closeBox();
	s_boxClosed = FALSE;
	if (TheWindowManager)
		s_box = MessageBoxOk(WarpzoneText::get("cnc-watch-title", L"Watching an online game"), UnicodeString(text), onBoxOk);
}

static std::string livePath(int i)
{
	char name[32];
	snprintf(name, sizeof(name), "WarpzoneLive%d.rep", i);
	std::string p = TheGlobalData->getPath_UserData().str();
	return p + name;
}

static void endStream(Stream &s)
{
	if (s.out)
	{
		fclose(s.out);
		s.out = nullptr;
	}
	s.ended = TRUE;
	s.safeBytes = s.bytes;
}

static void stopWatching(wz_client *c, const char *why)
{
	if (!s_watching)
		return;
	slog("stop watching: %s", why);
	s_watching = FALSE;
	for (Stream &s : s_streams)
		endStream(s);
	if (TheRecorder && TheRecorder->isLiveFeed())
		TheRecorder->setLiveFeedState(s_streams[s_play >= 0 ? s_play : 0].bytes, 0, TRUE);
	if (c && s_joined)
		wz_leave(c);
	s_joined = FALSE;
}

static void onData(const unsigned char *d, size_t len)
{
	if (len < 1)
		return;
	switch (d[0])
	{
	case 'N':
	{
		// a new match: the other buffer (the one being played may still be read)
		int i = (s_write == 0) ? 1 : 0;
		if (i == s_play)
			i = 1 - i;
		Stream &s = s_streams[i];
		endStream(s);
		s = Stream();
		s.path = livePath(i);
		s.out = fopen(s.path.c_str(), "wb");
		s.active = s.out != nullptr;
		s_write = s.active ? i : -1;
		slog("a match starts (%s)", s.path.c_str());
		break;
	}
	case 'D':
		if (s_write >= 0 && s_streams[s_write].out)
		{
			Stream &s = s_streams[s_write];
			fwrite(d + 1, 1, len - 1, s.out);
			s.bytes += (UnsignedInt)(len - 1);
		}
		break;
	case 'S':
		if (s_write >= 0 && len >= 9 && s_streams[s_write].out)
		{
			Stream &s = s_streams[s_write];
			fflush(s.out);	// the recorder reads what is on disk
			s.safeFrame = get32(d + 1);
			const UnsignedInt size = get32(d + 5);
			s.safeBytes = size <= s.bytes ? size : s.bytes;
		}
		break;
	case 'E':
		if (s_write >= 0)
		{
			endStream(s_streams[s_write]);
			slog("the match is over (%u bytes)", s_streams[s_write].bytes);
		}
		break;
	default:
		break;
	}
}

static void watchUpdate(wz_client *c)
{
	if (s_boxClosed)
	{
		s_boxClosed = FALSE;
		if (s_play < 0)
		{
			stopWatching(c, "closed while waiting");
			return;
		}
	}

	// the match being played
	if (s_play >= 0)
	{
		Stream &s = s_streams[s_play];
		if (TheRecorder->isLiveFeed())
		{
			TheRecorder->setLiveFeedState(s.safeBytes, s.safeFrame, s.ended);
			return;
		}
		if (TheGameLogic->isInGame())
			return;	// still tearing down
		// the replay ended or the player left it
		s_play = -1;
		s.active = FALSE;
		stopWatching(c, s.ended ? "the match is over" : "left the match");
		return;
	}

	// start the match the host streams, from the main menu
	if (s_write >= 0)
	{
		Stream &s = s_streams[s_write];
		// (from the main menu: during the intro the shell map would replace the match)
		if (s.active && s.safeFrame >= 1 && s.safeBytes > 0 && TheShell && TheShell->isShellActive()
			&& TheShell->getScreenCount() >= 1 && TheShell->isAnimFinished()
			&& (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) && !TheGameLogic->isLoadingMap())
		{
			closeBox();
			slog("starting playback: game mode %d, in game %d, screens %d, network %d", (int)TheGameLogic->getGameMode(),
				(int)TheGameLogic->isInGame(), TheShell->getScreenCount(), (int)(TheNetwork != nullptr));
			TheRecorder->setLiveFeed(TRUE);
			TheRecorder->setLiveFeedState(s.safeBytes, s.safeFrame, s.ended);
			if (TheRecorder->playbackFile(AsciiString(s.path.c_str())))
			{
				s_play = s_write;
				s_played = TRUE;
				slog("playing the match live from frame 0 (the stream is at frame %u)", s.safeFrame);
			}
			else
			{
				TheRecorder->setLiveFeed(FALSE);
				slog("the match's recording could not be played");
				showBox(WarpzoneText::get("cnc-watch-bad-recording", L"This game's recording could not be played (another version of the game?).").str());
				stopWatching(c, "playback failed");
			}
			return;
		}
	}

	// tell the player what is going on once the main menu is up
	if (!s_played && s_box == nullptr && s_boxDelay == 0 && TheShell && TheShell->isShellActive()
		&& TheShell->getScreenCount() >= 1 && TheShell->isAnimFinished())
	{
		s_boxDelay = 1;
		if (s_write < 0)
			showBox(WarpzoneText::get("cnc-watch-waiting", L"Connected as a spectator. The match shows here as soon as it starts (OK stops watching).").str());
	}
}

void launched(void *client)
{
	(void)client;
	s_watching = TRUE;
	s_joined = FALSE;
	s_played = FALSE;
	s_write = s_play = -1;
	s_boxDelay = 0;
	slog("the launcher joins a room as a spectator");
}

Bool watching() { return s_watching; }

Bool onEvent(void *client, const void *ev)
{
	wz_client *c = (wz_client *)client;
	const wz_event *e = (const wz_event *)ev;
	switch (e->type)
	{
	// host
	case WZ_EVENT_SPECTATOR_JOINED:
		s_viewers[e->peer] = Viewer();
		slog("a spectator joined (%s)", e->json ? e->json : "");
		return TRUE;
	case WZ_EVENT_SPECTATOR_CONNECTED:
		s_viewers[e->peer].connected = TRUE;
		slog("a spectator connected (%s)", e->json ? e->json : "");
		return TRUE;
	case WZ_EVENT_SPECTATOR_LEFT:
		s_viewers.erase(e->peer);
		slog("a spectator left");
		return TRUE;
	case WZ_EVENT_ROOM_UPDATED:
		return TRUE;
	default:
		break;
	}
	if (!s_watching)
	{
		if (e->type == WZ_EVENT_ROOM_HOSTED || e->type == WZ_EVENT_ROOM_CLOSED)
			s_viewers.clear();	// a new room (or none): nobody watches yet
		return FALSE;
	}

	// spectator
	switch (e->type)
	{
	case WZ_EVENT_ROOM_JOINED:
		s_joined = TRUE;
		slog("watching room (%s)", wz_is_spectating(c) ? "spectator" : "NOT as a spectator");
		return TRUE;
	case WZ_EVENT_PEER_CONNECTED:
	case WZ_EVENT_PEER_JOINED:
	case WZ_EVENT_PEER_PATH:
		return TRUE;
	case WZ_EVENT_PEER_DATA:
		if (e->channel == CHANNEL)
			onData(e->data, e->len);
		return TRUE;
	case WZ_EVENT_PEER_LEFT:
	case WZ_EVENT_ROOM_CLOSED:
	case WZ_EVENT_KICKED:
		// the host is gone: play to the end of what came
		for (Stream &s : s_streams)
			if (s.active)
				endStream(s);
		if (s_play < 0)
		{
			showBox(WarpzoneText::get("cnc-watch-closed", L"The game you were watching has closed.").str());
			stopWatching(c, "room closed");
		}
		return TRUE;
	case WZ_EVENT_ERROR:
		if (e->json && std::strstr(e->json, "\"join\""))
		{
			slog("error: %s", e->json);
			s_joined = FALSE;
			showBox(WarpzoneText::get("cnc-watch-refused", L"This game cannot be watched: it is over, or its host does not allow spectators.").str());
			stopWatching(c, "join failed");
			return TRUE;
		}
		return FALSE;
	default:
		return FALSE;
	}
}

void update(void *client)
{
	wz_client *c = (wz_client *)client;
	if (c == nullptr || TheRecorder == nullptr || TheGameLogic == nullptr)
		return;
	if (s_watching)
		watchUpdate(c);
	else if (wz_is_host(c))
		hostUpdate(c);
	else if (!s_viewers.empty())
		s_viewers.clear();
}

#endif // RTS_HAS_WARPZONE

} // namespace WarpzoneSpectate
