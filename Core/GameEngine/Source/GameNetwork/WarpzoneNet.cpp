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

// WarpzoneNet.cpp ////////////////////////////////////////////////////////////
// Warpzone: online play as a virtual LAN over Warpzone rooms. See WarpzoneNet.h.
//
// Wire format (peer channel 7, reliable, ordered per peer):
//   [kind 1][src ip 4][src port 2][dst ip 4][dst port 2][payload]
//   kind 1 = a whole datagram, 2 = the first part of one (the rest follows in the
//   next message from the same peer; a game datagram can be 1100 bytes, a
//   Warpzone message carries at most WZ_MAX_DATAGRAM), 3 = hello (no payload:
//   tells the host our address).
// A guest sends everything to the room host; the host delivers what is for it,
// forwards what is for another guest and fans broadcasts out to everybody.
////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include "GameNetwork/WarpzoneNet.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/udp.h"
#include "Common/WarpzoneMods.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <vector>

#ifdef RTS_HAS_WARPZONE
#include "warpzone.h"
#include "GameNetwork/GeneralsOnline/json.hpp"
#endif

namespace WarpzoneNet
{

static Bool s_online = FALSE;
static UnsignedInt s_vip = 0;
static UnicodeString s_status;

static void status(const wchar_t *fmt, ...)
{
	wchar_t buf[512];
	va_list ap;
	va_start(ap, fmt);
	vswprintf(buf, sizeof(buf) / sizeof(buf[0]), fmt, ap);
	va_end(ap);
	s_status = buf;
}

UnicodeString takeStatus()
{
	UnicodeString s = s_status;
	s_status.clear();
	return s;
}

Bool isBroadcast(UnsignedInt ip)
{
	return ip == 0xFFFFFFFFu || (ip & 0xFFu) == 0xFFu;
}

UnsignedInt localIP()
{
	if (s_vip == 0)
	{
		std::random_device rd;
		std::mt19937 gen(rd() ^ (UnsignedInt)std::chrono::steady_clock::now().time_since_epoch().count());
		std::uniform_int_distribution<UnsignedInt> d(1, 254);
		s_vip = (10u << 24) | (d(gen) << 16) | (d(gen) << 8) | d(gen);
	}
	return s_vip;
}

Bool online() { return s_online; }

#ifndef RTS_HAS_WARPZONE

void attach(void *, void (*)()) {}
Bool available() { return FALSE; }
void setOnline(Bool) {}
void bindPort(UnsignedShort) {}
void unbindPort(UnsignedShort) {}
Int write(UnsignedShort, const unsigned char *, UnsignedInt, UnsignedInt, UnsignedShort) { return -1; }
Int read(UnsignedShort, unsigned char *, UnsignedInt, sockaddr_in *) { return 0; }
void lanUpdate(Bool, Bool) {}
void launched(Int) {}
Bool takeOpenLobby() { return FALSE; }
UnsignedInt autoJoinHost() { return 0; }
void autoJoinDone() {}
void leaveRoom() {}
Bool onEvent(const void *) { return FALSE; }
Bool rankedAvailable() { return FALSE; }
void toggleRanked(const char *) {}
void leaveRankedQueue() {}
const char *rankedQueue() { return ""; }
Bool rankedMatch() { return FALSE; }
Int rankedPlayers() { return 0; }
Bool takeRankedCreate(UnsignedInt &) { return FALSE; }
Int rankedTeamOf(const UnicodeString &) { return -1; }
void rankedFinished(Bool) {}

#else

using json = nlohmann::json;

static const uint8_t CHANNEL = 7;
static const UnsignedShort LOBBY_PORT = 8086;
static const size_t HEADER = 13;

static wz_client *s_client = nullptr;
static void (*s_pump)() = nullptr;

struct Datagram
{
	UnsignedInt srcIP;
	UnsignedShort srcPort;
	std::vector<unsigned char> data;
};

struct Room
{
	std::string id;
	UnsignedInt hostIP;
	std::vector<unsigned char> announce;	// encrypted LAN datagram as the host sent it
};

enum State { IDLE, HOSTING, JOINING, GUEST };

static std::map<UnsignedShort, std::deque<Datagram>> s_ports;	// bound virtual ports
static State s_state = IDLE;
static std::string s_roomId;
static UnsignedInt s_roomHostIP = 0;
static Bool s_hostConnected = FALSE;
static wz_peer s_hostPeer = 0;
static std::map<UnsignedInt, wz_peer> s_guests;		// host: virtual address -> peer
static std::map<wz_peer, std::vector<unsigned char>> s_partial;	// first parts of split datagrams
static std::deque<std::vector<unsigned char>> s_pendingToHost;	// joining: queued for the host
static std::vector<Room> s_rooms;
static std::vector<unsigned char> s_announce;		// host: our last game announcement
static Bool s_announceDirty = FALSE;
static Bool s_inProgress = FALSE;
static Bool s_closed = FALSE;
static UnsignedInt s_lastMeta = 0;
static UnsignedInt s_lastList = 0;
static UnsignedInt s_lastPump = 0;
static UnsignedInt s_noGameSince = 0;
static UnsignedInt s_joinStarted = 0;
static Bool s_hostFailed = FALSE;
static Bool s_openLobby = FALSE;
static Bool s_seenGame = FALSE;		// the LAN layer had a game since we entered this room
static UnsignedInt s_autoJoin = 0;	// host address of the room the launcher joined	// hosting was refused: not again until the lobby reopens

// ranked (see WarpzoneNet.h)
static std::string s_queue;					// waiting in this queue
static Bool s_queueShown = FALSE;
static std::string s_matchId;				// the match (from match found to the report)
static std::string s_matchQueue;
static json s_matchTeams;					// [[username or account, ...], ...]
static Bool s_matchHostIsMe = FALSE;
static Bool s_matchJoining = FALSE;			// match found, its room not joined yet
static Bool s_matchCreate = FALSE;			// host: create the LAN game
static std::map<std::string, long long> s_accountOf;	// username -> account id (room peers and us)
static std::string s_myName;
static long long s_myAccount = -1;

static UnsignedInt nowMs()
{
	return (UnsignedInt)std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void netlog(const char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	fprintf(stderr, "Warpzone net: %s\n", buf);
	fflush(stderr);
}

static std::string ipString(UnsignedInt ip)
{
	char b[32];
	snprintf(b, sizeof(b), "%u.%u.%u.%u", PRINTF_IP_AS_4_INTS(ip));
	return b;
}

void attach(void *client, void (*pump)())
{
	s_client = (wz_client *)client;
	s_pump = pump;
}

Bool available() { return s_client != nullptr; }

void launched(Int how)
{
	if (how == 1)
	{
		// wz_handle_launch is joining already
		s_state = JOINING;
		s_seenGame = FALSE;
		s_roomId.clear();
		s_roomHostIP = 0;
		s_hostConnected = FALSE;
		s_joinStarted = nowMs();
		s_online = TRUE;
		s_openLobby = TRUE;
		netlog("the launcher joins a room");
	}
	else if (how == 2)
		s_openLobby = TRUE;
}

Bool takeOpenLobby()
{
	Bool r = s_openLobby;
	s_openLobby = FALSE;
	return r;
}

UnsignedInt autoJoinHost() { return s_autoJoin; }
void autoJoinDone() { s_autoJoin = 0; }

static void pump()
{
	// the game thread polls in GameEngine::update(); during loading screens the
	// transport still runs, so poll from here too (at most every 10 ms)
	UnsignedInt now = nowMs();
	if (s_pump && now - s_lastPump >= 10)
	{
		s_lastPump = now;
		s_pump();
	}
}

static void resetRoom()
{
	s_state = IDLE;
	s_roomId.clear();
	s_roomHostIP = 0;
	s_hostConnected = FALSE;
	s_hostPeer = 0;
	s_guests.clear();
	s_partial.clear();
	s_pendingToHost.clear();
	s_announce.clear();
	s_announceDirty = FALSE;
	s_inProgress = FALSE;
	s_closed = FALSE;
	s_noGameSince = 0;
	s_matchCreate = FALSE;
}

void leaveRoom()
{
	if (s_state != IDLE && s_client)
	{
		netlog("leaving room %s", s_roomId.c_str());
		wz_leave(s_client);
	}
	// a ranked match that never started is over (the server calls it abandoned); one that was
	// played keeps its id until the score screen reports it
	if (!s_matchId.empty() && !s_seenGame)
		s_matchId.clear();
	resetRoom();
}

void setOnline(Bool on)
{
	if (on && s_client == nullptr)
		on = FALSE;
	if (!on && s_online)
	{
		leaveRankedQueue();
		leaveRoom();
	}
	if (on && !s_online)
	{
		s_hostFailed = FALSE;
		netlog("online, address %s", ipString(localIP()).c_str());
		s_lastList = 0;
		s_rooms.clear();
	}
	s_online = on;
}

void bindPort(UnsignedShort port)
{
	s_ports[port].clear();
}

void unbindPort(UnsignedShort port)
{
	s_ports.erase(port);
}

static void deliver(UnsignedInt srcIP, UnsignedShort srcPort, UnsignedShort dstPort, const unsigned char *data, size_t len)
{
	auto it = s_ports.find(dstPort);
	if (it == s_ports.end())
		return;
	if (it->second.size() > 512)
		it->second.pop_front();
	Datagram d;
	d.srcIP = srcIP;
	d.srcPort = srcPort;
	d.data.assign(data, data + len);
	it->second.push_back(std::move(d));
}

static void put32(unsigned char *p, UnsignedInt v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void put16(unsigned char *p, UnsignedShort v) { p[0] = v >> 8; p[1] = (unsigned char)v; }
static UnsignedInt get32(const unsigned char *p) { return ((UnsignedInt)p[0] << 24) | ((UnsignedInt)p[1] << 16) | ((UnsignedInt)p[2] << 8) | p[3]; }
static UnsignedShort get16(const unsigned char *p) { return (UnsignedShort)((p[0] << 8) | p[1]); }

// a whole datagram (header + payload) to one peer, split in two when needed
static void sendTo(wz_peer peer, const std::vector<unsigned char> &msg)
{
	const size_t max = WZ_MAX_DATAGRAM;
	if (msg.size() <= max)
	{
		wz_send(s_client, peer, CHANNEL, msg.data(), msg.size(), 1);
		return;
	}
	std::vector<unsigned char> first(msg.begin(), msg.begin() + max);
	first[0] = 2;
	wz_send(s_client, peer, CHANNEL, first.data(), first.size(), 1);
	std::vector<unsigned char> rest(msg.begin(), msg.begin() + HEADER);
	rest.insert(rest.end(), msg.begin() + max, msg.end());
	wz_send(s_client, peer, CHANNEL, rest.data(), rest.size(), 1);
}

static std::vector<unsigned char> frame(UnsignedInt srcIP, UnsignedShort srcPort, UnsignedInt dstIP, UnsignedShort dstPort, const unsigned char *data, size_t len)
{
	std::vector<unsigned char> m(HEADER + len);
	m[0] = 1;
	put32(&m[1], srcIP);
	put16(&m[5], srcPort);
	put32(&m[7], dstIP);
	put16(&m[11], dstPort);
	if (len)
		memcpy(&m[HEADER], data, len);
	return m;
}

// host: route one datagram that came from `fromPeer` (0: from ourselves)
static void route(const std::vector<unsigned char> &m, wz_peer fromPeer)
{
	UnsignedInt src = get32(&m[1]);
	UnsignedShort srcPort = get16(&m[5]);
	UnsignedInt dst = get32(&m[7]);
	UnsignedShort dstPort = get16(&m[11]);
	if (isBroadcast(dst))
	{
		if (fromPeer != 0)
			deliver(src, srcPort, dstPort, m.data() + HEADER, m.size() - HEADER);
		for (auto &g : s_guests)
			if (g.second != fromPeer)
				sendTo(g.second, m);
	}
	else if (dst == localIP())
	{
		deliver(src, srcPort, dstPort, m.data() + HEADER, m.size() - HEADER);
	}
	else
	{
		auto it = s_guests.find(dst);
		if (it != s_guests.end() && it->second != fromPeer)
			sendTo(it->second, m);
	}
}

// decrypt a copy of a LAN lobby datagram (Transport's XOR) and look at it
static Bool readLanMessage(const unsigned char *buf, UnsignedInt len, LANMessage *out)
{
	const size_t hdr = sizeof(TransportMessageHeader);
	if (len < hdr + sizeof(LANMessage))
		return FALSE;
	std::vector<unsigned char> copy(buf, buf + len);
	UnsignedInt mask = 0x0000Fade;
	UnsignedInt *p = (UnsignedInt *)copy.data();
	for (UnsignedInt i = 0; i < len / 4; ++i)
	{
		p[i] = htonl(p[i]);
		p[i] ^= mask;
		mask += 0x00000321;
	}
	memcpy(out, copy.data() + hdr, sizeof(LANMessage));
	return TRUE;
}

// base64 (room metadata is at most 1024 bytes; an announcement is 482)
static const char *B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::string b64(const std::vector<unsigned char> &v)
{
	std::string s;
	for (size_t i = 0; i < v.size(); i += 3)
	{
		UnsignedInt n = (UnsignedInt)v[i] << 16;
		if (i + 1 < v.size()) n |= (UnsignedInt)v[i + 1] << 8;
		if (i + 2 < v.size()) n |= v[i + 2];
		s += B64[(n >> 18) & 63];
		s += B64[(n >> 12) & 63];
		s += i + 1 < v.size() ? B64[(n >> 6) & 63] : '=';
		s += i + 2 < v.size() ? B64[n & 63] : '=';
	}
	return s;
}

static std::vector<unsigned char> unb64(const std::string &s)
{
	std::vector<unsigned char> v;
	UnsignedInt n = 0;
	int bits = 0;
	for (char c : s)
	{
		const char *p = c ? std::strchr(B64, c) : nullptr;
		if (p == nullptr)
			continue;	// '=' and anything else
		n = (n << 6) | (UnsignedInt)(p - B64);
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			v.push_back((unsigned char)(n >> bits));
		}
	}
	return v;
}

// who sees the room and who may watch: the launcher's host choices (WARPZONE_HOST_OPTIONS,
// set when the player hosts from the launcher: {"visibility": "public" | "unlisted" |
// "friends", "entry": ..., "spectators": "everyone" | "friends" | "nobody"}), else a public
// room anybody may watch. Entry stays "open": the in-game lobby joins without a code, a
// private (unlisted) room is only found with its code or invite, a friends-only room only
// by the host's friends, and "approve" would need a host screen to admit players.
static std::string s_visibility;

static void applyHostOptions(json &opts)
{
	const char *env = std::getenv("WARPZONE_HOST_OPTIONS");
	json h = json::parse(env ? env : "{}", nullptr, false);
	if (!h.is_object())
		h = json::object();
	std::string v = h.contains("visibility") && h["visibility"].is_string() ? h["visibility"].get<std::string>() : "";
	if (v == "public" || v == "unlisted" || v == "friends")
		opts["visibility"] = v;
	std::string w = h.contains("spectators") && h["spectators"].is_string() ? h["spectators"].get<std::string>() : "";
	if (w == "everyone" || w == "friends" || w == "nobody")
		opts["spectators"] = w;
	s_visibility = opts["visibility"].get<std::string>();
	if (env)
		netlog("host options from the launcher: %s -> visibility %s, spectators %s", env,
			s_visibility.c_str(), opts["spectators"].get<std::string>().c_str());
}

static void hostRoom()
{
	json opts = {
		{"max_players", 8},
		{"visibility", "public"},
		{"entry", "open"},
		// anybody may watch (WarpzoneSpectate streams the match to them, also when it runs)
		{"spectators", "everyone"},
		{"spectator_delay_s", 0},
		{"metadata", {{"vip", std::to_string(localIP())}}},
	};
	applyHostOptions(opts);
	// Warpzone mods: the room carries the active mod set (the launcher syncs it for joiners)
	if (!WarpzoneMods::lockfileHash().empty())
		opts["lockfile"] = WarpzoneMods::lockfileHash();
	wz_host(s_client, opts.dump().c_str());
	s_state = HOSTING;
	s_seenGame = TRUE;
	s_roomId.clear();
	s_guests.clear();
	s_closed = FALSE;
	s_lastMeta = 0;
	netlog("hosting a room (address %s)", ipString(localIP()).c_str());
	status(L"%ls", WarpzoneText::get("cnc-net-hosting", L"Hosting an online game on Warpzone...").str());
}

static void joinRoom(const Room &r)
{
	if (s_state != IDLE)
		leaveRoom();
	s_state = JOINING;
	s_seenGame = FALSE;
	s_roomId = r.id;
	s_roomHostIP = r.hostIP;
	s_hostConnected = FALSE;
	s_joinStarted = nowMs();
	netlog("joining room %s (host %s)", r.id.c_str(), ipString(r.hostIP).c_str());
	status(L"%ls", WarpzoneText::get("cnc-net-connecting", L"Connecting to the game over Warpzone...").str());
	wz_join(s_client, r.id.c_str(), nullptr, nullptr);
}

Int write(UnsignedShort srcPort, const unsigned char *buf, UnsignedInt len, UnsignedInt ip, UnsignedShort port)
{
	pump();
	if (!s_online || s_client == nullptr)
		return (Int)len;	// dropped, like a cable that is not plugged in
	const UnsignedInt me = localIP();

	// the host's game announcement goes into the room's metadata (the lobby list);
	// a join request is a broadcast too (LANAPI::RequestGameJoin) naming the game's
	// host: in the lobby it joins that host's room
	UnsignedInt joinIP = 0;
	if (srcPort == LOBBY_PORT && port == LOBBY_PORT && isBroadcast(ip))
	{
		LANMessage msg;
		Bool ok = readLanMessage(buf, len, &msg);
		if (ok && msg.messageType == LANMessage::MSG_REQUEST_JOIN)
			joinIP = msg.GameToJoin.gameIP;
		if (ok && msg.messageType == LANMessage::MSG_GAME_ANNOUNCE)
		{
			std::vector<unsigned char> a(buf, buf + len);
			if (a != s_announce)
			{
				s_announce = a;
				s_announceDirty = TRUE;
			}
			s_inProgress = msg.GameInfo.inProgress ? TRUE : FALSE;
		}
	}

	if (ip == me)
	{
		deliver(me, srcPort, port, buf, len);
		return (Int)len;
	}

	std::vector<unsigned char> m = frame(me, srcPort, ip, port, buf, len);
	switch (s_state)
	{
	case HOSTING:
		route(m, 0);
		break;
	case GUEST:
		if (s_hostConnected)
			sendTo(s_hostPeer, m);
		break;
	case JOINING:
		if (ip == s_roomHostIP || isBroadcast(ip))
			if (s_pendingToHost.size() < 64)
				s_pendingToHost.push_back(m);
		break;
	case IDLE:
		for (const Room &r : s_rooms)
			if (r.hostIP == ip || (joinIP != 0 && r.hostIP == joinIP))
			{
				joinRoom(r);
				s_pendingToHost.push_back(m);
				break;
			}
		break;
	}
	return (Int)len;
}

Int read(UnsignedShort port, unsigned char *buf, UnsignedInt len, sockaddr_in *from)
{
	pump();
	auto it = s_ports.find(port);
	if (it == s_ports.end() || it->second.empty())
		return 0;
	Datagram d = std::move(it->second.front());
	it->second.pop_front();
	UnsignedInt n = (UnsignedInt)d.data.size();
	if (n > len)
		n = len;
	memcpy(buf, d.data.data(), n);
	if (from)
	{
		memset(from, 0, sizeof(*from));
		from->sin_family = AF_INET;
		from->sin_addr.s_addr = htonl(d.srcIP);
		from->sin_port = htons(d.srcPort);
	}
	return (Int)n;
}

void lanUpdate(Bool inGame, Bool amHost)
{
	if (!s_online || s_client == nullptr)
		return;
	UnsignedInt now = nowMs();

	if (inGame)
	{
		s_noGameSince = 0;
		if (s_state != IDLE)
			s_seenGame = TRUE;
	}
	else if (s_noGameSince == 0)
		s_noGameSince = now;

	// left the game (or it ended): leave its room after a moment (the goodbye packets go
	// first); a join that never got into the game gives up after 40 s
	if (s_state == GUEST || s_state == HOSTING)
	{
		if (s_seenGame ? (!inGame && now - s_noGameSince > 3000) : (now - s_joinStarted > (s_matchId.empty() ? 40000u : 90000u)))
		{
			if (!s_seenGame && !s_matchId.empty())
				status(L"%ls", WarpzoneText::get("cnc-ranked-no-start", L"The ranked match could not start: not everybody got into the game.").str());
			leaveRoom();
		}
	}
	if (s_state == JOINING && now - s_joinStarted > 30000)
	{
		netlog("joining room %s timed out", s_roomId.c_str());
		status(L"%ls", WarpzoneText::get("cnc-net-unreachable", L"Could not reach that game over Warpzone.").str());
		leaveRoom();
	}

	if (inGame && amHost && s_state == IDLE && !s_hostFailed)
		hostRoom();

	if (s_state == HOSTING && !s_roomId.empty())
	{
		if (s_announceDirty && now - s_lastMeta > 1500)
		{
			json meta = {{"vip", std::to_string(localIP())}, {"announce", b64(s_announce)}};
			wz_set_metadata(s_client, meta.dump().c_str());
			s_announceDirty = FALSE;
			s_lastMeta = now;
		}
		if (s_inProgress != s_closed)
		{
			s_closed = s_inProgress;
			wz_set_closed(s_client, s_closed ? 1 : 0);
		}
	}

	// the lobby: list the rooms and show their games
	if (s_state == IDLE && !inGame && now - s_lastList > 3000)
	{
		s_lastList = now;
		wz_list_rooms(s_client, 0);
	}
}

static void onRoomList(const char *js)
{
	json list = json::parse(js ? js : "[]", nullptr, false);
	if (!list.is_array())
		return;
	s_rooms.clear();
	for (const json &r : list)
	{
		if (!r.is_object() || !r.contains("metadata") || !r["metadata"].is_object())
			continue;
		const json &m = r["metadata"];
		Room room;
		room.id = r.value("id", std::string());
		room.hostIP = (UnsignedInt)std::strtoul(m.value("vip", std::string("0")).c_str(), nullptr, 10);
		room.announce = unb64(m.value("announce", std::string()));
		if (room.id.empty() || room.hostIP == 0 || room.hostIP == localIP() || room.announce.empty())
			continue;
		s_rooms.push_back(room);
		if (s_state == IDLE)
			deliver(room.hostIP, LOBBY_PORT, LOBBY_PORT, room.announce.data(), room.announce.size());
	}
}

static void onPeerData(const wz_event *e)
{
	if (e->len < HEADER)
		return;
	std::vector<unsigned char> m(e->data, e->data + e->len);
	auto part = s_partial.find(e->peer);
	if (part != s_partial.end())
	{
		std::vector<unsigned char> whole = part->second;
		whole[0] = 1;
		whole.insert(whole.end(), m.begin() + HEADER, m.end());
		s_partial.erase(part);
		m.swap(whole);
	}
	else if (m[0] == 2)
	{
		s_partial[e->peer] = m;
		return;
	}
	UnsignedInt src = get32(&m[1]);
	if (s_state == HOSTING)
	{
		if (src != 0 && !isBroadcast(src))
			s_guests[src] = e->peer;
		if (m[0] == 3 || m[0] == 4)
			return;
		route(m, e->peer);
	}
	else if (s_state == GUEST)
	{
		if (m[0] == 4)
		{
			// ranked: the host of the match room says who it is (its virtual address)
			if (!s_hostConnected || s_hostPeer == e->peer)
			{
				s_hostPeer = e->peer;
				s_roomHostIP = src;
				s_autoJoin = src;
				const Bool first = !s_hostConnected;
				s_hostConnected = TRUE;
				if (first)
				{
					netlog("ranked: the match host is %s", ipString(src).c_str());
					std::vector<unsigned char> hello = frame(localIP(), 0, src, 0, nullptr, 0);
					hello[0] = 3;
					sendTo(s_hostPeer, hello);
					while (!s_pendingToHost.empty())
					{
						sendTo(s_hostPeer, s_pendingToHost.front());
						s_pendingToHost.pop_front();
					}
				}
			}
			return;
		}
		if (m[0] == 3)
			return;
		deliver(src, get16(&m[5]), get16(&m[11]), m.data() + HEADER, m.size() - HEADER);
	}
}

// ---- ranked --------------------------------------------------------------------------

static std::string ascii(const UnicodeString &u)
{
	std::string out;
	for (Int i = 0; i < u.getLength(); ++i)
	{
		const UnsignedInt c = (UnsignedInt)u.getCharAt(i);
		out += c < 0x80 ? (char)c : '?';
	}
	return out;
}

static UnicodeString wideOf(const std::string &s)
{
	UnicodeString u;
	u.translate(s.c_str());
	return u;
}

static Bool sameName(const std::string &slot, const std::string &account)
{
	// the LAN name may be the account name cut to the lobby's length
	if (slot.empty() || slot.size() > account.size())
		return FALSE;
	for (size_t i = 0; i < slot.size(); ++i)
		if (tolower((unsigned char)slot[i]) != tolower((unsigned char)account[i]))
			return FALSE;
	return slot.size() == account.size() || slot.size() >= 10;
}

static Bool isMe(const json &who)
{
	if (who.is_string())
		return !s_myName.empty() && (who.get<std::string>() == s_myName || (s_myAccount >= 0 && who.get<std::string>() == std::to_string(s_myAccount)));
	if (who.is_number_integer())
		return s_myAccount >= 0 && who.get<long long>() == s_myAccount;
	if (who.is_object())
		return (who.contains("account") && isMe(who["account"])) || (who.contains("username") && isMe(who["username"]))
			|| (who.contains("id") && isMe(who["id"]));
	return FALSE;
}

static std::string nameOf(const json &who)
{
	if (who.is_string())
		return who.get<std::string>();
	if (who.is_object() && who.contains("username") && who["username"].is_string())
		return who["username"].get<std::string>();
	return std::string();
}

static long long accountOf(const json &who)
{
	if (who.is_number_integer())
		return who.get<long long>();
	if (who.is_object())
	{
		for (const char *k : {"account", "id", "account_id"})
			if (who.contains(k) && who[k].is_number_integer())
				return who[k].get<long long>();
	}
	if (isMe(who))
		return s_myAccount;
	auto it = s_accountOf.find(nameOf(who));
	return it != s_accountOf.end() ? it->second : -1;
}

static Int myTeam()
{
	if (!s_matchTeams.is_array())
		return -1;
	for (size_t t = 0; t < s_matchTeams.size(); ++t)
		if (s_matchTeams[t].is_array())
			for (const json &who : s_matchTeams[t])
				if (isMe(who))
					return (Int)t;
	return -1;
}

Bool rankedAvailable()
{
	return s_online && s_client != nullptr;
}

const char *rankedQueue() { return s_queue.c_str(); }

void leaveRankedQueue()
{
	if (s_queue.empty() || s_client == nullptr)
		return;
	wz_leave_queue(s_client);
	netlog("left the ranked queue %s", s_queue.c_str());
	s_queue.clear();
	status(L"%ls", WarpzoneText::get("cnc-ranked-stopped", L"Stopped searching for a ranked match.").str());
}

void toggleRanked(const char *queue)
{
	if (s_client == nullptr || queue == nullptr)
		return;
	if (s_queue == queue)
	{
		leaveRankedQueue();
		return;
	}
	if (!s_queue.empty())
		wz_leave_queue(s_client);
	s_matchId.clear();
	s_matchJoining = FALSE;
	const std::string &lock = WarpzoneMods::lockfileHash();
	wz_queue(s_client, queue, lock.empty() ? nullptr : lock.c_str());
	s_queue = queue;
	s_queueShown = FALSE;
	netlog("ranked queue %s (ruleset %s)", queue, lock.empty() ? "stock" : lock.c_str());
	status(L"%ls", WarpzoneText::get("cnc-ranked-searching", L"Searching for a ranked { $queue } match... Click the button again to stop.",
		WarpzoneText::Arg("queue", wideOf(queue))).str());
}

Bool rankedMatch()
{
	return !s_matchId.empty() && (s_matchJoining || s_state != IDLE);
}

Int rankedPlayers()
{
	Int n = 0;
	if (s_matchTeams.is_array())
		for (const json &t : s_matchTeams)
			if (t.is_array())
				n += (Int)t.size();
	if (n >= 2)
		return n;
	return s_matchQueue == "2v2" ? 4 : 2;
}

Bool takeRankedCreate(UnsignedInt &seed)
{
	if (!s_matchCreate || s_state != HOSTING)
		return FALSE;
	s_matchCreate = FALSE;
	seed = 2166136261u;
	for (unsigned char c : s_matchId)
		seed = (seed ^ c) * 16777619u;
	return TRUE;
}

Int rankedTeamOf(const UnicodeString &name)
{
	const std::string n = ascii(name);
	if (!s_matchTeams.is_array())
		return -1;
	for (size_t t = 0; t < s_matchTeams.size(); ++t)
		if (s_matchTeams[t].is_array())
			for (const json &who : s_matchTeams[t])
			{
				const std::string w = nameOf(who);
				if (!w.empty() && sameName(n, w))
					return (Int)t;
				if (w.empty() && who.is_number_integer())
				{
					auto it = s_accountOf.find(n);
					if (it != s_accountOf.end() && it->second == who.get<long long>())
						return (Int)t;
				}
			}
	return -1;
}

void rankedFinished(Bool victory)
{
	if (s_matchId.empty() || s_client == nullptr)
		return;
	const std::string id = s_matchId;
	s_matchId.clear();
	const Int mine = myTeam();
	if (mine < 0 || !s_matchTeams.is_array() || s_matchTeams.size() < 2)
	{
		netlog("ranked %s: our team is unknown, no report (teams %s)", id.c_str(), s_matchTeams.dump().c_str());
		return;
	}
	json winners = json::array(), losers = json::array();
	for (size_t t = 0; t < s_matchTeams.size(); ++t)
	{
		const Bool won = ((Int)t == mine) == (victory ? true : false);
		if (!s_matchTeams[t].is_array())
			continue;
		for (const json &who : s_matchTeams[t])
		{
			const long long a = accountOf(who);
			if (a < 0)
			{
				// an incomplete report is refused: the others' reports rate the match
				netlog("ranked %s: no account id for %s, not reporting", id.c_str(), who.dump().c_str());
				return;
			}
			(won ? winners : losers).push_back(a);
		}
	}
	json report = {{"placements", json::array({winners, losers})}};
	wz_report_match(s_client, id.c_str(), report.dump().c_str());
	netlog("ranked %s: reported %s (%s)", id.c_str(), report.dump().c_str(), victory ? "won" : "lost");
	status(L"%ls", WarpzoneText::get(victory ? "cnc-ranked-won" : "cnc-ranked-lost",
		victory ? L"Ranked match won: the result goes to the Warpzone ladder." : L"Ranked match lost: the result goes to the Warpzone ladder.").str());
}

static void onMatchFound(const char *js)
{
	json j = json::parse(js ? js : "{}", nullptr, false);
	if (!j.is_object())
		return;
	const json &mid = j.contains("match_id") ? j["match_id"] : json();
	s_matchId = mid.is_string() ? mid.get<std::string>() : mid.dump();
	s_matchQueue = j.contains("queue") && j["queue"].is_string() ? j["queue"].get<std::string>() : s_queue;
	s_matchTeams = j.contains("teams") ? j["teams"] : json();
	s_matchHostIsMe = j.contains("host") && isMe(j["host"]);
	s_matchJoining = TRUE;
	s_matchCreate = FALSE;
	s_queue.clear();
	if (s_state != IDLE)
		resetRoom();	// the library moves us into the match room
	netlog("ranked match %s found (%s): %s, host %s", s_matchId.c_str(), s_matchQueue.c_str(), s_matchTeams.dump().c_str(),
		j.contains("host") ? j["host"].dump().c_str() : "?");
	// play under the account's name: the host puts the teams together by the slot names
	if (TheLAN && !s_myName.empty() && TheLAN->GetMyGame() == nullptr)
		TheLAN->RequestSetName(wideOf(s_myName));
	status(L"%ls", WarpzoneText::get("cnc-ranked-found", L"Ranked { $queue } match found: the game is set up and starts by itself.",
		WarpzoneText::Arg("queue", wideOf(s_matchQueue))).str());
}

static void onMatchRoomJoined(const json &j)
{
	s_matchJoining = FALSE;
	Bool host = j.is_object() && j.contains("host") && j["host"].is_boolean() && j["host"].get<bool>();
	if (!host && s_matchHostIsMe)
		host = TRUE;
	resetRoom();
	if (j.is_object() && j.contains("room") && j["room"].is_object())
		s_roomId = j["room"].value("id", std::string());
	s_seenGame = FALSE;
	s_joinStarted = nowMs();
	s_online = TRUE;
	if (host)
	{
		s_state = HOSTING;
		s_matchCreate = TRUE;
		netlog("ranked: hosting the match in room %s (address %s)", s_roomId.c_str(), ipString(localIP()).c_str());
	}
	else
	{
		s_state = GUEST;
		s_roomHostIP = 0;
		s_hostConnected = FALSE;
		netlog("ranked: in the match room %s, waiting for the host", s_roomId.c_str());
	}
}

// ranked host: every player's account id by username (guests only see the host join), so
// every player can report the placements with all accounts
static const uint8_t ACCOUNTS_CHANNEL = 8;

static void sendAccounts()
{
	if (s_matchId.empty() || s_state != HOSTING || s_client == nullptr)
		return;
	json o = json::object();
	for (const auto &a : s_accountOf)
		o[a.first] = a.second;
	if (!s_myName.empty() && s_myAccount >= 0)
		o[s_myName] = s_myAccount;
	const std::string d = o.dump();
	wz_broadcast(s_client, ACCOUNTS_CHANNEL, d.data(), d.size(), 1);
}

static void onAccounts(const wz_event *e)
{
	json o = json::parse(std::string((const char *)e->data, e->len), nullptr, false);
	if (!o.is_object())
		return;
	for (auto it = o.begin(); it != o.end(); ++it)
		if (it.value().is_number_integer())
			s_accountOf[it.key()] = it.value().get<long long>();
}

Bool onEvent(const void *ev)
{
	const wz_event *e = (const wz_event *)ev;
	switch (e->type)
	{
	case WZ_EVENT_LOGGED_IN:
	case WZ_EVENT_REGISTERED:
	{
		// who we are (ranked: our team, our account id); WarpzoneServices reads it too
		json j = json::parse(e->json ? e->json : "{}", nullptr, false);
		json a = (j.is_object() && j.contains("account")) ? j["account"] : j;
		if (a.is_object())
		{
			if (a.contains("id") && a["id"].is_number_integer())
				s_myAccount = a["id"].get<long long>();
			if (a.contains("username") && a["username"].is_string())
				s_myName = a["username"].get<std::string>();
			if (!s_myName.empty() && s_myAccount >= 0)
				s_accountOf[s_myName] = s_myAccount;
		}
		return FALSE;
	}
	case WZ_EVENT_QUEUED:
	{
		json j = json::parse(e->json ? e->json : "{}", nullptr, false);
		netlog("queue: %s", e->json ? e->json : "");
		if (j.is_object() && j.contains("queued") && j["queued"].is_boolean() && !j["queued"].get<bool>() && s_matchId.empty())
			s_queue.clear();
		else if (!s_queueShown && j.is_object() && j.contains("waiting") && j["waiting"].is_number_integer())
		{
			s_queueShown = TRUE;
			status(L"%ls", WarpzoneText::get("cnc-ranked-waiting", L"In the ranked { $queue } queue: { $waiting } waiting. The match starts by itself.",
				WarpzoneText::Arg("queue", wideOf(s_queue)), WarpzoneText::Arg("waiting", (Int)j["waiting"].get<long long>())).str());
		}
		return TRUE;
	}
	case WZ_EVENT_MATCH_FOUND:
		onMatchFound(e->json);
		return TRUE;
	case WZ_EVENT_MATCH_FINISHED:
	{
		json j = json::parse(e->json ? e->json : "{}", nullptr, false);
		const std::string state = j.is_object() ? j.value("state", std::string()) : std::string();
		netlog("ranked match finished: %s", e->json ? e->json : "");
		if (state == "rated")
			status(L"%ls", WarpzoneText::get("cnc-ranked-rated", L"Your ranked match was rated: see the ladder in the Warpzone launcher.").str());
		else if (!state.empty())
			status(L"%ls", WarpzoneText::get("cnc-ranked-unrated", L"Your ranked match was not rated ({ $state }).", WarpzoneText::Arg("state", wideOf(state))).str());
		return TRUE;
	}
	case WZ_EVENT_MATCH_REPORTED:
		netlog("ranked report: %s", e->json ? e->json : "");
		return TRUE;
	case WZ_EVENT_ROOM_LIST:
		onRoomList(e->json);
		return TRUE;
	case WZ_EVENT_ROOM_HOSTED:
	{
		json j = json::parse(e->json ? e->json : "{}", nullptr, false);
		if (s_state == HOSTING && j.is_object() && j.contains("room") && j["room"].is_object())
		{
			s_roomId = j["room"].value("id", std::string());
			s_announceDirty = TRUE;
			s_lastMeta = 0;
			netlog("room %s hosted (%s)", s_roomId.c_str(), s_visibility.c_str());
			if (s_visibility == "friends")
				status(L"%ls", WarpzoneText::get("cnc-net-online-friends", L"Your game is online for your Warpzone friends: they see it in their Online lobby and can join from the launcher.").str());
			else if (s_visibility == "unlisted")
			{
				std::string code = j.contains("code") && j["code"].is_string() ? j["code"].get<std::string>() : "";
				UnicodeString w;
				w.translate(code.c_str());
				status(L"%ls", WarpzoneText::get("cnc-net-online-private", L"Your private game is online: other players join it with the code { $code }.", WarpzoneText::Arg("code", w)).str());
			}
			else
				status(L"%ls", WarpzoneText::get("cnc-net-online", L"Your game is online: other Warpzone players see it in their Online lobby.").str());
		}
		return TRUE;
	}
	case WZ_EVENT_ROOM_JOINED:
		if (s_matchJoining)
		{
			onMatchRoomJoined(json::parse(e->json ? e->json : "{}", nullptr, false));
			return TRUE;
		}
		if (s_state == JOINING)
		{
			s_state = GUEST;
			json j = json::parse(e->json ? e->json : "{}", nullptr, false);
			if (j.is_object() && j.contains("room") && j["room"].is_object())
			{
				const json &r = j["room"];
				if (s_roomId.empty())
					s_roomId = r.value("id", std::string());
				if (s_roomHostIP == 0 && r.contains("metadata") && r["metadata"].is_object())
				{
					// joined from the launcher: find the game in the room's announcement
					const json &m = r["metadata"];
					s_roomHostIP = (UnsignedInt)std::strtoul(m.value("vip", std::string("0")).c_str(), nullptr, 10);
					std::vector<unsigned char> a = unb64(m.value("announce", std::string()));
					if (s_roomHostIP != 0 && !a.empty())
						deliver(s_roomHostIP, LOBBY_PORT, LOBBY_PORT, a.data(), a.size());
					s_autoJoin = s_roomHostIP;
				}
			}
			netlog("joined room %s (host %s)", s_roomId.c_str(), ipString(s_roomHostIP).c_str());
		}
		return TRUE;
	case WZ_EVENT_PEER_CONNECTED:
		if (!s_matchId.empty() && (s_state == HOSTING || s_state == GUEST))
		{
			// ranked: the server made the room, so nobody knows the host's virtual address yet:
			// the host says hello (kind 4) to everybody, guests answer with theirs (kind 3)
			std::vector<unsigned char> hello = frame(localIP(), 0, 0, 0, nullptr, 0);
			hello[0] = s_state == HOSTING ? 4 : 3;
			sendTo(e->peer, hello);
			sendAccounts();
			netlog("ranked: peer connected (%s)", e->json ? e->json : "");
			return TRUE;
		}
		if (s_state == GUEST && !s_hostConnected)
		{
			s_hostPeer = e->peer;
			s_hostConnected = TRUE;
			netlog("connected to the host (%s)", e->json ? e->json : "");
			std::vector<unsigned char> hello = frame(localIP(), 0, s_roomHostIP, 0, nullptr, 0);
			hello[0] = 3;
			sendTo(s_hostPeer, hello);
			while (!s_pendingToHost.empty())
			{
				sendTo(s_hostPeer, s_pendingToHost.front());
				s_pendingToHost.pop_front();
			}
		}
		else if (s_state == HOSTING)
			netlog("guest connected (%s)", e->json ? e->json : "");
		return TRUE;
	case WZ_EVENT_PEER_DATA:
		if (e->channel == ACCOUNTS_CHANNEL)
		{
			onAccounts(e);
			return TRUE;
		}
		if (e->channel != CHANNEL)
			return FALSE;
		onPeerData(e);
		return TRUE;
	case WZ_EVENT_PEER_LEFT:
		if (s_state == HOSTING)
		{
			for (auto it = s_guests.begin(); it != s_guests.end();)
				it = (it->second == e->peer) ? s_guests.erase(it) : std::next(it);
		}
		else if (s_state == GUEST && e->peer == s_hostPeer)
		{
			netlog("the host left");
			s_hostConnected = FALSE;
		}
		s_partial.erase(e->peer);
		return TRUE;
	case WZ_EVENT_ROOM_CLOSED:
	case WZ_EVENT_KICKED:
		if (s_state != IDLE)
		{
			netlog("room closed");
			s_state = IDLE;
			s_roomId.clear();
			s_hostConnected = FALSE;
			s_guests.clear();
		}
		return TRUE;
	case WZ_EVENT_PEER_JOINED:
	{
		json j = json::parse(e->json ? e->json : "{}", nullptr, false);
		if (j.is_object() && j.contains("username") && j["username"].is_string() && j.contains("account") && j["account"].is_number_integer())
			s_accountOf[j["username"].get<std::string>()] = j["account"].get<long long>();
		sendAccounts();
		return TRUE;
	}
	case WZ_EVENT_PEER_PATH:
	case WZ_EVENT_KNOCKING:
		return TRUE;
	case WZ_EVENT_ERROR:
		if (e->json && (std::strstr(e->json, "\"op\":\"queue\"") || std::strstr(e->json, "\"op\":\"report")))
		{
			netlog("ranked error: %s", e->json);
			if (std::strstr(e->json, "\"op\":\"queue\"") && !s_queue.empty())
			{
				s_queue.clear();
				json j = json::parse(e->json, nullptr, false);
				std::string msg = j.is_object() ? j.value("message", std::string()) : std::string();
				if (std::strstr(e->json, "needs_account"))
					status(L"%ls", WarpzoneText::get("cnc-net-needs-account", L"Online play needs a Warpzone player name: pick one in the Warpzone launcher.").str());
				else
					status(L"%ls", WarpzoneText::get("cnc-ranked-failed", L"Ranked play is not available: { $error }", WarpzoneText::Arg("error", wideOf(msg))).str());
			}
			return TRUE;
		}
		if (s_state != IDLE && e->json && (std::strstr(e->json, "\"host\"") || std::strstr(e->json, "\"join\"")))
		{
			netlog("error: %s", e->json);
			if (std::strstr(e->json, "needs_account"))
				status(L"%ls", WarpzoneText::get("cnc-net-needs-account", L"Online play needs a Warpzone player name: pick one in the Warpzone launcher.").str());
			else
				status(L"%ls", WarpzoneText::get("cnc-net-failed", L"Warpzone: the online game could not be opened.").str());
			if (s_state == HOSTING)
				s_hostFailed = TRUE;
			s_state = IDLE;
			s_roomId.clear();
			s_pendingToHost.clear();
			return TRUE;
		}
		return FALSE;
	default:
		return FALSE;
	}
}

#endif // RTS_HAS_WARPZONE

} // namespace WarpzoneNet
