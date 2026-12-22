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

// WarpzoneRejoin.cpp /////////////////////////////////////////////////////////
// Warpzone: rejoining a running LAN game. See WarpzoneRejoin.h for the protocol.
////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include "GameNetwork/WarpzoneRejoin.h"
#include "GameNetwork/WarpzoneNet.h"

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/udp.h"

#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#ifdef _WIN32
typedef int socklen_t;	// winsock takes int lengths
#endif

namespace
{

UnsignedInt nowMs()
{
	return timeGetTime();
}

void setNonBlocking(SOCKET s, Bool on)
{
	unsigned long flag = on ? 1 : 0;
#ifdef _WIN32
	ioctlsocket(s, FIONBIO, &flag);
#else
	int flags = fcntl(s, F_GETFL, 0);
	if (flags >= 0)
		fcntl(s, F_SETFL, on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK));
	(void)flag;
#endif
}

void closeSocket(SOCKET &s)
{
	if (s != INVALID_SOCKET)
	{
		closesocket(s);
		s = INVALID_SOCKET;
	}
}

Bool wouldBlock()
{
	const int err = WSAGetLastError();
	return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEALREADY
#ifndef _WIN32
		|| err == EAGAIN
#endif
		;
}

/// Reads what is there into buf; FALSE if the peer closed or failed.
Bool recvSome(SOCKET s, std::string &buf)
{
	char tmp[4096];
	for (;;)
	{
		const int n = recv(s, tmp, sizeof(tmp), 0);
		if (n > 0)
		{
			buf.append(tmp, n);
			continue;
		}
		if (n == 0)
			return FALSE;
		return wouldBlock();
	}
}

Bool sendAll(SOCKET s, const char *data, size_t len)
{
	while (len > 0)
	{
		const int n = send(s, data, (int)len, 0);
		if (n <= 0)
			return FALSE;
		data += n;
		len -= n;
	}
	return TRUE;
}

AsciiString userDataFile(const char *name)
{
	AsciiString path = TheGlobalData->getPath_UserData();
	path.concat(name);
	return path;
}

// ------------------------------------------------------------------------------------------------
// Service (running game)
// ------------------------------------------------------------------------------------------------

enum ServiceState { SERVICE_IDLE, SERVICE_READ_REQUEST, SERVICE_WAIT_SCHEDULE, SERVICE_WAIT_FRAME };

SOCKET s_listen = INVALID_SOCKET;
UnsignedInt s_listenIP = 0;

struct ServiceRequest
{
	ServiceState state = SERVICE_IDLE;
	SOCKET sock = INVALID_SOCKET;
	UnsignedInt peerIP = 0;
	Int slot = -1;
	UnsignedInt endFrame = 0;
	UnsignedInt since = 0;
	std::string in;
} s_request;

void finishRequest(const char *reply)
{
	if (reply && s_request.sock != INVALID_SOCKET)
	{
		setNonBlocking(s_request.sock, FALSE);
		sendAll(s_request.sock, reply, strlen(reply));
	}
	closeSocket(s_request.sock);
	s_request = ServiceRequest();
}

Bool openListener(UnsignedInt ip)
{
	closeSocket(s_listen);
	s_listen = socket(AF_INET, SOCK_STREAM, 0);
	if (s_listen == INVALID_SOCKET)
		return FALSE;
	int one = 1;
	setsockopt(s_listen, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(WZ_REJOIN_PORT);
	addr.sin_addr.s_addr = htonl(ip);
	if (bind(s_listen, (sockaddr *)&addr, sizeof(addr)) != 0 || listen(s_listen, 2) != 0)
	{
		closeSocket(s_listen);
		return FALSE;
	}
	setNonBlocking(s_listen, TRUE);
	s_listenIP = ip;
	return TRUE;
}

/// Checks the request line; returns the reply for a refusal or nullptr to go ahead.
const char *validateRequest()
{
	if (!TheNetwork->isPacketRouter())
		return "WZREJOIN-NO router\n";
	const Int slot = s_request.slot;
	GameSlot *gSlot = (slot >= 0 && slot < MAX_SLOTS) ? TheGameInfo->getSlot(slot) : nullptr;
	if (gSlot == nullptr || !gSlot->isHuman())
		return "WZREJOIN-NO slot\n";
	if (TheNetwork->isPlayerConnected(slot))
		return "WZREJOIN-NO wait\n";	// still on the disconnect screen
	Player *player = ThePlayerList->getPlayerFromSlotIndex(slot);
	if (player == nullptr || TheVictoryConditions->hasSinglePlayerBeenDefeated(player))
		return "WZREJOIN-NO defeated\n";
	return nullptr;
}

void sendRecording()
{
	const AsciiString path = TheRecorder->getRecordingPath();
	std::vector<char> data;
	if (FILE *f = fopen(path.str(), "rb"))
	{
		char buf[65536];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
			data.insert(data.end(), buf, buf + n);
		fclose(f);
	}
	if (data.empty())
	{
		finishRequest("WZREJOIN-NO recording\n");
		return;
	}
	char header[160];
	// connected slots
	UnsignedInt mask = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (TheNetwork->isPlayerConnected(i) || i == s_request.slot)
			mask |= (1u << i);
	snprintf(header, sizeof(header), "WZREJOIN-OK %u %u %u %u %u %u\n",
		s_request.endFrame, TheNetwork->getRunAhead(), TheNetwork->getFrameRate(),
		TheNetwork->getLocalPlayerID(), mask, (unsigned)data.size());
	setNonBlocking(s_request.sock, FALSE);
	const Bool ok = sendAll(s_request.sock, header, strlen(header)) && sendAll(s_request.sock, data.data(), data.size());
	fprintf(stderr, "WarpzoneRejoin: sent %u bytes of recording to slot %d (live from frame %u)%s\n",
		(unsigned)data.size(), s_request.slot, s_request.endFrame, ok ? "" : " - FAILED");
	finishRequest(nullptr);
}

} // namespace

void WarpzoneRejoin::serviceUpdate()
{
	if (TheNetwork == nullptr || TheLAN == nullptr || TheGameInfo == nullptr || !TheGameLogic->isInGame()
		|| TheGameLogic->isLoadingMap() || TheNetwork->isCatchingUp())
		return;

	const UnsignedInt ip = TheLAN->GetLocalIP();
	if (ip == 0)
		return;
	if (s_listen == INVALID_SOCKET || s_listenIP != ip)
	{
		static UnsignedInt lastTry = 0;
		if (nowMs() - lastTry < 5000)
			return;
		lastTry = nowMs();
		if (!openListener(ip))
			return;
	}

	if (s_request.state == SERVICE_IDLE)
	{
		sockaddr_in addr;
		socklen_t len = sizeof(addr);
		SOCKET s = accept(s_listen, (sockaddr *)&addr, &len);
		if (s == INVALID_SOCKET)
			return;
		setNonBlocking(s, TRUE);
		s_request.sock = s;
		s_request.peerIP = ntohl(addr.sin_addr.s_addr);
		s_request.state = SERVICE_READ_REQUEST;
		s_request.since = nowMs();
	}

	switch (s_request.state)
	{
	case SERVICE_READ_REQUEST:
	{
		if (!recvSome(s_request.sock, s_request.in) || nowMs() - s_request.since > 10000)
		{
			finishRequest(nullptr);
			return;
		}
		const size_t eol = s_request.in.find('\n');
		if (eol == std::string::npos)
			return;
		int version = 0, slot = -1;
		if (sscanf(s_request.in.c_str(), "WZREJOIN %d %d", &version, &slot) != 2 || version != 1)
		{
			finishRequest("WZREJOIN-NO request\n");
			return;
		}
		s_request.slot = slot;
		if (const char *refusal = validateRequest())
		{
			finishRequest(refusal);
			return;
		}
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_WZ_PLAYER_REJOIN);
		msg->appendIntegerArgument(slot);
		msg->appendIntegerArgument((Int)s_request.peerIP);
		s_request.state = SERVICE_WAIT_SCHEDULE;
		s_request.since = nowMs();
		fprintf(stderr, "WarpzoneRejoin: slot %d asks to rejoin from %u.%u.%u.%u\n", slot,
			(s_request.peerIP >> 24) & 0xff, (s_request.peerIP >> 16) & 0xff, (s_request.peerIP >> 8) & 0xff, s_request.peerIP & 0xff);
		break;
	}
	case SERVICE_WAIT_SCHEDULE:
		if (nowMs() - s_request.since > 30000)
			finishRequest("WZREJOIN-NO timeout\n");
		break;
	case SERVICE_WAIT_FRAME:
		// The recording holds frame J-1 once the logic has moved on to frame J.
		if (TheGameLogic->getFrame() >= s_request.endFrame)
			sendRecording();
		else if (nowMs() - s_request.since > 60000)
			finishRequest("WZREJOIN-NO timeout\n");
		break;
	default:
		break;
	}
}

void WarpzoneRejoin::onRejoinScheduled(Int slot, UnsignedInt endFrame)
{
	if (s_request.state == SERVICE_WAIT_SCHEDULE && s_request.slot == slot)
	{
		s_request.endFrame = endFrame;
		s_request.state = SERVICE_WAIT_FRAME;
		s_request.since = nowMs();
	}
}

void WarpzoneRejoin::serviceShutdown()
{
	if (s_request.state != SERVICE_IDLE)
		finishRequest("WZREJOIN-NO over\n");
	closeSocket(s_listen);
	s_listenIP = 0;
}

// ------------------------------------------------------------------------------------------------
// Ticket
// ------------------------------------------------------------------------------------------------

namespace
{
const UnsignedInt TICKET_MAX_AGE_SECONDS = 3 * 60 * 60;

struct Ticket
{
	Int slot = -1;
	std::vector<UnsignedInt> hosts;
	UnicodeString gameName;
};

Bool readTicket(Ticket &t)
{
	FILE *f = fopen(userDataFile("WarpzoneRejoin.txt").str(), "r");
	if (f == nullptr)
		return FALSE;
	char line[512];
	long long written = 0;
	while (fgets(line, sizeof(line), f))
	{
		unsigned v;
		if (sscanf(line, "slot=%d", &t.slot) == 1)
			continue;
		if (sscanf(line, "time=%lld", &written) == 1)
			continue;
		if (strncmp(line, "host=", 5) == 0 && sscanf(line + 5, "%x", &v) == 1)
		{
			t.hosts.push_back(v);
			continue;
		}
		if (strncmp(line, "game=", 5) == 0)
		{
			AsciiString name(line + 5);
			name.trim();
			t.gameName.translate(name);
		}
	}
	fclose(f);
	const long long now = (long long)time(nullptr);
	return t.slot >= 0 && !t.hosts.empty() && now >= written && now - written < TICKET_MAX_AGE_SECONDS;
}
} // namespace

void WarpzoneRejoin::writeTicket(const GameInfo *game, Int localSlot)
{
	if (game == nullptr || localSlot < 0 || WarpzoneNet::online())	// rejoin is LAN only (TCP)
		return;
	FILE *f = fopen(userDataFile("WarpzoneRejoin.txt").str(), "w");
	if (f == nullptr)
		return;
	fprintf(f, "slot=%d\ntime=%lld\n", localSlot, (long long)time(nullptr));
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (i != localSlot && slot && slot->isHuman())
			fprintf(f, "host=%x\n", slot->getIP());
	}
	AsciiString name;
	if (const GameSlot *host = game->getConstSlot(0))
		name.translate(host->getName());
	fprintf(f, "game=%s\n", name.str());
	fclose(f);
}

void WarpzoneRejoin::deleteTicket()
{
	remove(userDataFile("WarpzoneRejoin.txt").str());
}

Bool WarpzoneRejoin::hasTicket(UnicodeString *gameName)
{
	Ticket t;
	if (!readTicket(t))
		return FALSE;
	if (gameName)
		*gameName = t.gameName;
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
// Client (rejoiner)
// ------------------------------------------------------------------------------------------------

namespace
{
enum ClientPhase { PHASE_CONNECT, PHASE_CONNECTING, PHASE_READ_HEADER, PHASE_READ_BODY, PHASE_RETRY_WAIT };

struct Client
{
	WarpzoneRejoin::ClientState state = WarpzoneRejoin::CLIENT_IDLE;
	ClientPhase phase = PHASE_CONNECT;
	Ticket ticket;
	size_t hostIndex = 0;
	Bool sawWait = FALSE;
	UnsignedInt localIP = 0;
	UnsignedInt phaseStart = 0;
	UnsignedInt deadline = 0;
	SOCKET sock = INVALID_SOCKET;
	std::string in;
	size_t bodyLeft = 0;
	FILE *out = nullptr;
	RejoinCatchUp result;
	UnicodeString error;
} s_client;

void clientFail(const wchar_t *text)
{
	closeSocket(s_client.sock);
	if (s_client.out)
	{
		fclose(s_client.out);
		s_client.out = nullptr;
	}
	s_client.error = text;
	s_client.state = WarpzoneRejoin::CLIENT_FAILED;
	fprintf(stderr, "WarpzoneRejoin: rejoin failed: %ls\n", text);
}

void clientNextHost()
{
	closeSocket(s_client.sock);
	s_client.in.clear();
	++s_client.hostIndex;
	s_client.phase = PHASE_CONNECT;
}

void clientFinish()
{
	fclose(s_client.out);
	s_client.out = nullptr;
	closeSocket(s_client.sock);

	// The game setup comes from the recording's header.
	RecorderClass *reader = NEW RecorderClass;
	AsciiString options;
	const Bool ok = reader->openCatchUpFeed(s_client.result.logPath, options);
	reader->closeCatchUpFeed();
	delete reader;
	if (!ok || options.isEmpty())
	{
		clientFail(WarpzoneText::get("cnc-rejoin-read", L"The running game's recording could not be read.").str());
		return;
	}
	s_client.result.gameOptions = options;
	s_client.state = WarpzoneRejoin::CLIENT_DONE;
	fprintf(stderr, "WarpzoneRejoin: got the recording, live from frame %u\n", s_client.result.endFrame);
}
} // namespace

Bool WarpzoneRejoin::clientStart(UnsignedInt localIP)
{
	clientReset();
	if (!readTicket(s_client.ticket))
		return FALSE;
	s_client.localIP = localIP;
	s_client.state = CLIENT_BUSY;
	s_client.phase = PHASE_CONNECT;
	s_client.deadline = nowMs() + 120000;
	s_client.result.localSlot = s_client.ticket.slot;
	s_client.result.logPath = userDataFile("WarpzoneRejoinFeed.rep");
	return TRUE;
}

WarpzoneRejoin::ClientState WarpzoneRejoin::clientUpdate()
{
	if (s_client.state != CLIENT_BUSY)
		return s_client.state;
	if (nowMs() > s_client.deadline)
	{
		clientFail(WarpzoneText::get("cnc-rejoin-timeout", L"The running game did not answer in time.").str());
		return s_client.state;
	}

	switch (s_client.phase)
	{
	case PHASE_RETRY_WAIT:
		if (nowMs() - s_client.phaseStart > 3000)
		{
			s_client.hostIndex = 0;
			s_client.sawWait = FALSE;
			s_client.phase = PHASE_CONNECT;
		}
		break;

	case PHASE_CONNECT:
	{
		if (s_client.hostIndex >= s_client.ticket.hosts.size())
		{
			if (s_client.sawWait)
			{
				s_client.phase = PHASE_RETRY_WAIT;
				s_client.phaseStart = nowMs();
				break;
			}
			clientFail(WarpzoneText::get("cnc-rejoin-not-found", L"No running game found for this player.").str());
			break;
		}
		s_client.sock = socket(AF_INET, SOCK_STREAM, 0);
		if (s_client.sock == INVALID_SOCKET)
		{
			clientFail(WarpzoneText::get("cnc-rejoin-socket", L"Could not open a network socket.").str());
			break;
		}
		// Bind to our LAN address so the game sees us there (several local instances use 127.0.0.N).
		sockaddr_in local;
		memset(&local, 0, sizeof(local));
		local.sin_family = AF_INET;
		local.sin_addr.s_addr = htonl(s_client.localIP);
		bind(s_client.sock, (sockaddr *)&local, sizeof(local));
		setNonBlocking(s_client.sock, TRUE);
		sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_port = htons(WZ_REJOIN_PORT);
		addr.sin_addr.s_addr = htonl(s_client.ticket.hosts[s_client.hostIndex]);
		if (connect(s_client.sock, (sockaddr *)&addr, sizeof(addr)) != 0 && !wouldBlock())
		{
			clientNextHost();
			break;
		}
		s_client.phase = PHASE_CONNECTING;
		s_client.phaseStart = nowMs();
		break;
	}

	case PHASE_CONNECTING:
	{
		fd_set wr;
		FD_ZERO(&wr);
		FD_SET(s_client.sock, &wr);
		timeval tv = { 0, 0 };
		if (select((int)s_client.sock + 1, nullptr, &wr, nullptr, &tv) > 0)
		{
			int err = 0;
			socklen_t len = sizeof(err);
			getsockopt(s_client.sock, SOL_SOCKET, SO_ERROR, (char *)&err, &len);
			if (err != 0)
			{
				clientNextHost();
				break;
			}
			char request[64];
			snprintf(request, sizeof(request), "WZREJOIN 1 %d\n", s_client.ticket.slot);
			setNonBlocking(s_client.sock, FALSE);
			const Bool sent = sendAll(s_client.sock, request, strlen(request));
			setNonBlocking(s_client.sock, TRUE);
			if (!sent)
			{
				clientNextHost();
				break;
			}
			s_client.in.clear();
			s_client.phase = PHASE_READ_HEADER;
			s_client.phaseStart = nowMs();
		}
		else if (nowMs() - s_client.phaseStart > 3000)
		{
			clientNextHost();
		}
		break;
	}

	case PHASE_READ_HEADER:
	{
		const Bool open = recvSome(s_client.sock, s_client.in);
		const size_t eol = s_client.in.find('\n');
		if (eol == std::string::npos)
		{
			if (!open || nowMs() - s_client.phaseStart > 60000)
				clientNextHost();
			break;
		}
		const std::string line = s_client.in.substr(0, eol);
		if (line.compare(0, 12, "WZREJOIN-NO ") == 0)
		{
			const std::string reason = line.substr(12);
			fprintf(stderr, "WarpzoneRejoin: host %u refused: %s\n", (unsigned)s_client.hostIndex, reason.c_str());
			if (reason == "wait")
				s_client.sawWait = TRUE;
			if (reason == "defeated" || reason == "over")
			{
				clientFail(WarpzoneText::get("cnc-rejoin-over", L"The running game is over for this player.").str());
				break;
			}
			clientNextHost();
			break;
		}
		unsigned endFrame, runAhead, frameRate, router, mask, size;
		if (sscanf(line.c_str(), "WZREJOIN-OK %u %u %u %u %u %u", &endFrame, &runAhead, &frameRate, &router, &mask, &size) != 6)
		{
			clientNextHost();
			break;
		}
		s_client.result.endFrame = endFrame;
		s_client.result.runAhead = runAhead;
		s_client.result.frameRate = frameRate;
		s_client.result.packetRouterSlot = router;
		s_client.result.connectedMask = mask;
		s_client.out = fopen(s_client.result.logPath.str(), "wb");
		if (s_client.out == nullptr)
		{
			clientFail(WarpzoneText::get("cnc-rejoin-write", L"Could not write the running game's recording.").str());
			break;
		}
		const std::string rest = s_client.in.substr(eol + 1);
		s_client.in.clear();
		s_client.bodyLeft = size;
		const size_t now = rest.size() < s_client.bodyLeft ? rest.size() : s_client.bodyLeft;
		fwrite(rest.data(), 1, now, s_client.out);
		s_client.bodyLeft -= now;
		s_client.phase = PHASE_READ_BODY;
		s_client.phaseStart = nowMs();
		if (s_client.bodyLeft == 0)
			clientFinish();
		break;
	}

	case PHASE_READ_BODY:
	{
		const Bool open = recvSome(s_client.sock, s_client.in);
		const size_t now = s_client.in.size() < s_client.bodyLeft ? s_client.in.size() : s_client.bodyLeft;
		fwrite(s_client.in.data(), 1, now, s_client.out);
		s_client.bodyLeft -= now;
		s_client.in.clear();
		if (s_client.bodyLeft == 0)
			clientFinish();
		else if (!open || nowMs() - s_client.phaseStart > 60000)
			clientFail(WarpzoneText::get("cnc-rejoin-broken", L"The connection to the running game broke off.").str());
		break;
	}
	}
	return s_client.state;
}

const RejoinCatchUp &WarpzoneRejoin::clientResult()
{
	return s_client.result;
}

UnicodeString WarpzoneRejoin::clientError()
{
	return s_client.error;
}

void WarpzoneRejoin::clientReset()
{
	closeSocket(s_client.sock);
	if (s_client.out)
		fclose(s_client.out);
	s_client = Client();
}
