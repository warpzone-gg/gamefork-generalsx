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

// WarpzoneServices.cpp ///////////////////////////////////////////////////////
// Warpzone: per-account saves with cloud sync, warp mode, the warp menu and
// leaderboards. See WarpzoneServices.h.
//
// Threads: the blocking libwarpzone calls (wz_sync_*, wz_accounts_*) run on one
// worker thread, in order; what they find comes back to the game thread through
// a queue that update() drains. The wz_client (leaderboards, presence) lives on
// the game thread.
////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneText.h"

#include "Common/WarpzoneServices.h"
#include "Common/WarpzoneVanilla.h"

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameClient/Display.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/WarpzoneNet.h"
#include "Common/WarpzoneSpectate.h"
#include "Common/SkirmishBattleHonors.h"
#include "Common/OptionPreferences.h"
#include "Common/WarpzoneSplit.h"
#include "GameClient/ClientInstance.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif

#ifdef RTS_HAS_WARPZONE
#include "warpzone.h"
#ifdef SAGE_USE_SDL3
#include <SDL3/SDL.h>
#endif
#include "GameNetwork/GeneralsOnline/json.hpp"
#endif

#ifndef _WIN32
extern int __argc;
extern char **__argv;
#endif

extern void destroyQuitMenu();

namespace Warpzone
{

#ifndef RTS_HAS_WARPZONE

AsciiString userDataDir(const AsciiString &) { return AsciiString::TheEmptyString; }
Bool commonWindowed(Bool current) { return current; }
void applyCommonSettings(OptionPreferences &) {}
void applyCommandLine() {}
Bool enabled() { return FALSE; }
UnicodeString accountName() { return UnicodeString::TheEmptyString; }
void onProgressChanged() {}
Bool isWarp() { return FALSE; }
void update() {}
void onEngineQuit() {}
Bool onShellReady() { return FALSE; }
void warpNow() {}
Bool takeAutoStartSkirmish() { return FALSE; }
void onSkirmishStarted() {}
void onGameSaved(const AsciiString &, const AsciiString &, const UnicodeString &) {}
void onSaveDeleted(const AsciiString &) {}
void onSkirmishFinished(Bool, UnsignedInt) {}
Bool unlockAchievement(const char *) { return FALSE; }
UnicodeString takeUnlockedText() { return UnicodeString::TheEmptyString; }
void warpMenuOpened(GameWindow *, GameWindow *, GameWindow *, GameWindow *, GameWindow *) {}
void warpMenuClosed() {}
Bool warpMenuButton(Int) { return FALSE; }
Bool saveWarpGame() { return FALSE; }

#else

using json = nlohmann::json;

static const char *GAME = "command-conquer-generals";
static const char *WARP_SAVE = "Warp.sav";
static const char *BOARD_WINS = "skirmish-wins";
static const char *BOARD_FASTEST = "fastest-victory-hard";

// ---- state --------------------------------------------------------------------

static Bool s_init = FALSE;
static Bool s_enabled = FALSE;
static Bool s_warp = FALSE;
static std::string s_account = "primary";	// the seat-1 account (local id)
static std::string s_saveDir;					// <account dir>/Save/
static std::string s_userDir;					// the account dir, with separator
static std::string s_username;				// for the warp menu
static Bool s_autoStartSkirmish = FALSE;
static Bool s_openSkirmishSetup = FALSE;
static Bool s_warpPending = FALSE;		// waiting for the first sync to decide
static Bool s_savedForExit = FALSE;
static wz_client *s_client = nullptr;
static Bool s_clientTried = FALSE;

static void wzlog(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	std::fprintf(stderr, "[warpzone] ");
	std::vfprintf(stderr, fmt, ap);
	std::fprintf(stderr, "\n");
	std::fflush(stderr);
	va_end(ap);
}

static int wzicmp(const char *a, const char *b)
{
	for (;; ++a, ++b)
	{
		int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
		if (ca != cb || ca == 0)
			return ca - cb;
	}
}

static std::string takeString(char *s)
{
	if (s == nullptr)
		return std::string();
	std::string r(s);
	wz_string_free(s);
	return r;
}

static json parse(const std::string &s)
{
	if (s.empty())
		return json();
	json j = json::parse(s, nullptr, false);
	return j.is_discarded() ? json() : j;
}

static std::string utf8(const UnicodeString &u)
{
	std::string out;
	for (Int i = 0; i < u.getLength(); ++i)
	{
		UnsignedInt c = (UnsignedInt)u.getCharAt(i);
		if (c < 0x80) out += (char)c;
		else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
		else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
	}
	return out;
}

static UnicodeString wide(const std::string &s)
{
	UnicodeString u;
	size_t i = 0;
	while (i < s.size())
	{
		UnsignedInt c = (unsigned char)s[i++];
		if (c >= 0xE0 && i + 1 < s.size()) { c = ((c & 0x0F) << 12) | ((s[i] & 0x3F) << 6) | (s[i + 1] & 0x3F); i += 2; }
		else if (c >= 0xC0 && i < s.size()) { c = ((c & 0x1F) << 6) | (s[i] & 0x3F); i += 1; }
		u.concat((WideChar)c);
	}
	return u;
}

static Bool fileExists(const std::string &p)
{
	struct stat st;
	return stat(p.c_str(), &st) == 0;
}

static long long fileMtime(const std::string &p)
{
	struct stat st;
	return stat(p.c_str(), &st) == 0 ? (long long)st.st_mtime : 0;
}

static Bool copyFile(const std::string &from, const std::string &to)
{
	FILE *in = std::fopen(from.c_str(), "rb");
	if (!in)
		return FALSE;
	std::string tmp = to + ".part";
	FILE *out = std::fopen(tmp.c_str(), "wb");
	if (!out) { std::fclose(in); return FALSE; }
	char buf[65536];
	size_t n;
	Bool ok = TRUE;
	while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0)
		if (std::fwrite(buf, 1, n, out) != n) { ok = FALSE; break; }
	std::fclose(in);
	if (std::fclose(out) != 0) ok = FALSE;
	if (!ok) { std::remove(tmp.c_str()); return FALSE; }
	std::remove(to.c_str());
	return std::rename(tmp.c_str(), to.c_str()) == 0;
}

static std::vector<std::string> listSaves(const std::string &dir)
{
	std::vector<std::string> out;
#ifdef _WIN32
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA((dir + "*.sav").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(fd.cFileName); } while (FindNextFileA(h, &fd));
		FindClose(h);
	}
#else
	// the engine's FindFirstFile compat works on Windows-style patterns too, but plain POSIX is simpler here
	if (DIR *d = opendir(dir.c_str()))
	{
		while (struct dirent *e = readdir(d))
		{
			std::string n = e->d_name;
			if (n.size() > 4 && wzicmp(n.c_str() + n.size() - 4, ".sav") == 0)
				out.push_back(n);
		}
		closedir(d);
	}
#endif
	return out;
}

// ---- SHA-256 (the warp state's player-set key, as warpzone-kit computes it) -------

static std::string sha256hex8(const std::string &msg)
{
	static const uint32_t k[64] = {
		0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
		0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
		0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
		0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
		0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
		0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
	uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	std::string m = msg;
	uint64_t bits = (uint64_t)msg.size() * 8;
	m += (char)0x80;
	while (m.size() % 64 != 56) m += (char)0;
	for (int i = 7; i >= 0; --i) m += (char)((bits >> (i * 8)) & 0xff);
	auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
	for (size_t off = 0; off < m.size(); off += 64)
	{
		uint32_t w[64];
		for (int i = 0; i < 16; ++i)
			w[i] = ((uint32_t)(unsigned char)m[off + i * 4] << 24) | ((uint32_t)(unsigned char)m[off + i * 4 + 1] << 16) |
				((uint32_t)(unsigned char)m[off + i * 4 + 2] << 8) | (uint32_t)(unsigned char)m[off + i * 4 + 3];
		for (int i = 16; i < 64; ++i)
		{
			uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
			uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
			w[i] = w[i - 16] + s0 + w[i - 7] + s1;
		}
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
		for (int i = 0; i < 64; ++i)
		{
			uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
			uint32_t ch = (e & f) ^ (~e & g);
			uint32_t t1 = hh + S1 + ch + k[i] + w[i];
			uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
			uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
			uint32_t t2 = S0 + mj;
			hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
	}
	char out[17];
	std::snprintf(out, sizeof(out), "%08x%08x", (unsigned)h[0], (unsigned)h[1]);
	return out;
}

// ---- worker thread -------------------------------------------------------------------

static std::mutex s_mutex;
static std::condition_variable s_cv;
static std::deque<std::function<void()>> s_jobs;
static std::deque<std::function<void()>> s_results;	// run on the game thread
static std::thread s_worker;
static Bool s_stop = FALSE;
static std::atomic<int> s_busy(0);

static void workerMain()
{
	for (;;)
	{
		std::function<void()> job;
		{
			std::unique_lock<std::mutex> lock(s_mutex);
			s_cv.wait(lock, [] { return s_stop || !s_jobs.empty(); });
			if (s_jobs.empty())
				return;
			job = std::move(s_jobs.front());
			s_jobs.pop_front();
		}
		try { job(); } catch (...) { wzlog("a background job failed"); }
		--s_busy;
	}
}

static void enqueue(std::function<void()> job)
{
	if (!s_enabled)
		return;
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		if (!s_worker.joinable())
			s_worker = std::thread(workerMain);
		++s_busy;
		s_jobs.push_back(std::move(job));
	}
	s_cv.notify_one();
}

static void post(std::function<void()> fn)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	s_results.push_back(std::move(fn));
}

// ---- sync (worker thread) ---------------------------------------------------------

static void uploadSave(const std::string &name)
{
	std::string r = takeString(wz_sync_upload_blob(s_account.c_str(), GAME, name.c_str(), nullptr));
	wzlog("upload %s: %s", name.c_str(), r.empty() ? wz_last_error() : "ok");
}

static void putSave(const std::string &name, const std::string &meta)
{
	std::string path = s_saveDir + name;
	if (wz_sync_put_blob(s_account.c_str(), GAME, name.c_str(), path.c_str(), meta.empty() ? nullptr : meta.c_str()) != 0)
	{
		wzlog("store %s: %s", name.c_str(), wz_last_error());
		return;
	}
	uploadSave(name);
}

static void syncSaves()
{
	json list = parse(takeString(wz_sync_saves(s_account.c_str(), GAME)));
	std::vector<std::string> known;
	if (list.is_array())
	{
		for (const json &s : list)
		{
			if (!s.is_object() || !s.contains("name") || !s["name"].is_string())
				continue;
			std::string name = s["name"].get<std::string>();
			std::string state = s.value("state", std::string());
			std::string local = (s.contains("local") && s["local"].is_string()) ? s["local"].get<std::string>() : std::string();
			if (name.size() < 5 || wzicmp(name.c_str() + name.size() - 4, ".sav") != 0 || name.find_first_of("/\\") != std::string::npos)
				continue;
			known.push_back(name);
			std::string target = s_saveDir + name;
			if (state == "cloud" || state == "cloud_newer")
			{
				if (state == "cloud" && fileExists(target))
				{
					// a file of the same name that was never stored: keep both
					std::string other = s_saveDir + name.substr(0, name.size() - 4) + "-cloud.sav";
					json p = parse(takeString(wz_sync_download_blob(s_account.c_str(), GAME, name.c_str(), nullptr)));
					if (p.is_string() && copyFile(p.get<std::string>(), other))
						wzlog("cloud save %s kept as %s", name.c_str(), other.c_str());
					continue;
				}
				json p = parse(takeString(wz_sync_download_blob(s_account.c_str(), GAME, name.c_str(), nullptr)));
				if (p.is_string() && copyFile(p.get<std::string>(), target))
					wzlog("downloaded %s", name.c_str());
				else
					wzlog("download %s failed: %s", name.c_str(), wz_last_error());
			}
			else if (state == "conflict")
			{
				std::string other = s_saveDir + name.substr(0, name.size() - 4) + "-cloud.sav";
				json p = parse(takeString(wz_sync_download_blob(s_account.c_str(), GAME, name.c_str(), nullptr)));
				if (p.is_string() && copyFile(p.get<std::string>(), other))
					wzlog("conflict on %s: the cloud copy is %s", name.c_str(), other.c_str());
				wz_sync_resolve_save(s_account.c_str(), GAME, name.c_str(), "keep_local", nullptr);
				putSave(name, std::string());
			}
			else if (!fileExists(target))
			{
				// stored here but gone from the save folder: put it back (deleting goes through the game)
				if (!local.empty() && copyFile(local, target))
					wzlog("restored %s", name.c_str());
				if (state == "local" || state == "local_newer")
					uploadSave(name);
			}
			else if (!local.empty() && fileMtime(target) > fileMtime(local) + 1)
			{
				putSave(name, std::string());	// changed while Warpzone was off
			}
			else if (state == "local" || state == "local_newer")
			{
				uploadSave(name);
			}
		}
	}
	// saves that were never stored (adopted from the old folder, or made with Warpzone off)
	for (const std::string &name : listSaves(s_saveDir))
	{
		Bool found = FALSE;
		for (const std::string &k : known)
			if (wzicmp(k.c_str(), name.c_str()) == 0) { found = TRUE; break; }
		if (!found)
			putSave(name, std::string());
	}
}

static json readWarpState()
{
	json all = parse(takeString(wz_sync_get(s_account.c_str(), GAME, "_wz.warp")));
	std::string key = sha256hex8(s_account);
	if (all.is_object() && all.contains(key) && all[key].is_object())
		return all[key];
	return json();
}

static void writeWarpState(const std::string &mode, const json &settings, const std::string &save)
{
	json all = parse(takeString(wz_sync_get(s_account.c_str(), GAME, "_wz.warp")));
	if (!all.is_object())
		all = json::object();
	json st = json::object();
	st["mode"] = mode;
	st["settings"] = settings.is_null() ? json::object() : settings;
	st["save"] = save.empty() ? json() : json(save);
	st["updated_at"] = (long long)std::time(nullptr);
	all[sha256hex8(s_account)] = st;
	std::string v = all.dump();
	if (wz_sync_set(s_account.c_str(), GAME, "_wz.warp", v.c_str(), 1) != 0)
		wzlog("warp state: %s", wz_last_error());
	std::string r = takeString(wz_sync_flush(s_account.c_str(), GAME, nullptr));
	wzlog("warp state %s save=%s (%s)", mode.c_str(), save.empty() ? "-" : save.c_str(), r.empty() ? "queued" : "sent");
}

// ---- settings and progress sync (worker thread) ---------------------------------------
// Options.ini (the player's own choices, not the machine's: no resolution, graphics or
// network keys), the player's CommandMap.ini (key bindings, loaded over the stock ones) and
// SkirmishStats.ini (stats, skirmish Elo, battle honors, Generals' Challenge medals and
// completed generals) follow the account. WarpzoneSync.ini remembers what the file and the
// account's store held at the last sync: what changed on one side goes to the other; when
// both changed, settings take the account's and progress is merged (counts: the bigger,
// medals and honors: both).

static std::atomic<bool> s_settingsSynced(false);	// the first sync of the settings is done
static std::atomic<bool> s_optionsApplied(false);		// ... and it changed Options.ini

static const char *const SYNCED_OPTIONS[] = {
	"AirUnitGroundIndicator", "ArchiveReplays", "CameraPitch", "CampaignDifficulty",
	"CursorCaptureEnabledInFullscreenGame", "CursorCaptureEnabledInFullscreenMenu",
	"CursorCaptureEnabledInWindowedGame", "CursorCaptureEnabledInWindowedMenu",
	"DrawScrollAnchor", "GameSpeed", "GameTimeFontSize", "GameWindowTransitionSpeedMultiplier",
	"LanguageFilter", "MaxCameraHeight", "MinCameraHeight", "MoneyTransactionVolume", "MoveScrollAnchor",
	"NetworkLatencyFontSize", "PlayerInfoListFontSize", "PlayerObserverEnabled", "RenderFpsFontSize",
	"ResolutionFontAdjustment", "Retaliation", "SaveCameraInReplays", "ScreenEdgeScrollEnabledInFullscreenApp",
	"ScreenEdgeScrollEnabledInWindowedApp", "ScrollFactor", "ShowMoneyPerMinute", "SystemTimeFontSize",
	"UseAlternateMouse", "UseCameraInReplays", "UseDoubleClickAttackMove", "UseRightMouseScrollWithAlternateMouse",
	nullptr };

enum SyncKind { SYNC_OPTIONS, SYNC_TEXT, SYNC_PROGRESS };
struct SyncItem { const char *key; std::string file; SyncKind kind; };

static std::string prefFile(const char *base)
{
	const UnsignedInt id = rts::ClientInstance::getInstanceId();
	char b[96];
	if (WarpzoneSplit::sharedUserDir(id))
		std::snprintf(b, sizeof(b), "%s_Instance%.2u.ini", base, id);
	else
		std::snprintf(b, sizeof(b), "%s.ini", base);
	return b;
}

static std::vector<SyncItem> syncItems()
{
	std::vector<SyncItem> v;
	v.push_back({"settings.options", prefFile("Options"), SYNC_OPTIONS});
	v.push_back({"settings.keymap", "CommandMap.ini", SYNC_TEXT});
	v.push_back({"progress.stats", prefFile("SkirmishStats"), SYNC_PROGRESS});
	return v;
}

static Bool readText(const std::string &path, std::string &out)
{
	out.clear();
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return FALSE;
	char buf[8192];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 256 * 1024)
		out.append(buf, n);
	std::fclose(f);
	return TRUE;
}

static Bool writeText(const std::string &path, const std::string &text)
{
	std::string tmp = path + ".part";
	FILE *f = std::fopen(tmp.c_str(), "wb");
	if (!f)
		return FALSE;
	Bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	if (std::fclose(f) != 0)
		ok = FALSE;
	if (!ok) { std::remove(tmp.c_str()); return FALSE; }
	std::remove(path.c_str());
	return std::rename(tmp.c_str(), path.c_str()) == 0;
}

static std::string trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// a UserPreferences file ("key = value" lines) as a JSON object, in key order
static json readPrefs(const std::string &path)
{
	json o = json::object();
	std::string text;
	if (!readText(path, text))
		return o;
	size_t pos = 0;
	while (pos < text.size())
	{
		size_t nl = text.find('\n', pos);
		std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
		pos = nl == std::string::npos ? text.size() : nl + 1;
		size_t eq = line.find('=');
		if (eq == std::string::npos)
			continue;
		std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
		if (!k.empty() && !v.empty())
			o[k] = v;
	}
	return o;
}

static Bool writePrefs(const std::string &path, const json &o)
{
	std::string text;
	for (auto it = o.begin(); it != o.end(); ++it)
		if (it.value().is_string())
			text += it.key() + " = " + it.value().get<std::string>() + "\n";
	return writeText(path, text);
}

static Bool syncedOption(const std::string &k)
{
	for (const char *const *p = SYNCED_OPTIONS; *p; ++p)
		if (k == *p)
			return TRUE;
	return FALSE;
}

// what of a file goes to the account (json null: nothing there)
static json localValue(const SyncItem &it)
{
	const std::string path = s_userDir + it.file;
	if (!fileExists(path))
		return json();
	if (it.kind == SYNC_TEXT)
	{
		std::string t;
		readText(path, t);
		return t.empty() ? json() : json(t);
	}
	json o = readPrefs(path);
	if (it.kind == SYNC_OPTIONS)
	{
		json f = json::object();
		for (auto e = o.begin(); e != o.end(); ++e)
			if (syncedOption(e.key()))
				f[e.key()] = e.value();
		o = f;
	}
	return o.empty() ? json() : o;
}

// the account's value into the file (Options.ini keeps this machine's own keys)
static Bool applyValue(const SyncItem &it, const json &v)
{
	const std::string path = s_userDir + it.file;
	if (it.kind == SYNC_TEXT)
		return v.is_string() && writeText(path, v.get<std::string>());
	if (!v.is_object())
		return FALSE;
	json o = it.kind == SYNC_OPTIONS ? readPrefs(path) : json::object();
	for (auto e = v.begin(); e != v.end(); ++e)
		if (e.value().is_string() && (it.kind != SYNC_OPTIONS || syncedOption(e.key())))
			o[e.key()] = e.value();
	return writePrefs(path, o);
}

static Bool isInt(const std::string &s, long long &v)
{
	if (s.empty())
		return FALSE;
	char *end = nullptr;
	v = std::strtoll(s.c_str(), &end, 10);
	return end && *end == 0;
}

// progress from two machines: counts take the bigger, medal and honor bits both, a "yes" stays
static json mergeProgress(const json &local, const json &remote)
{
	json out = remote.is_object() ? remote : json::object();
	if (!local.is_object())
		return out;
	for (auto e = local.begin(); e != local.end(); ++e)
	{
		if (!e.value().is_string())
			continue;
		const std::string k = e.key(), l = e.value().get<std::string>();
		if (!out.contains(k) || !out[k].is_string())
		{
			out[k] = l;
			continue;
		}
		const std::string r = out[k].get<std::string>();
		long long a = 0, b = 0;
		if (isInt(l, a) && isInt(r, b))
		{
			long long m = (k == "Challenge" || k == "Honors") ? (a | b) : (a > b ? a : b);
			out[k] = std::to_string(m);
		}
		else if (wzicmp(l.c_str(), "yes") == 0 || wzicmp(l.c_str(), "true") == 0)
			out[k] = l;
	}
	return out;
}

static unsigned long long fnv(const std::string &s)
{
	unsigned long long h = 1469598103934665603ULL;
	for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
	return h;
}

static std::string hashOf(const json &v)
{
	if (v.is_null())
		return "-";
	char b[24];
	std::snprintf(b, sizeof(b), "%016llx", fnv(v.dump()));
	return b;
}

// WarpzoneSync.ini: "<key> <file hash> <store hash>" per line
static std::map<std::string, std::pair<std::string, std::string>> readSyncState()
{
	std::map<std::string, std::pair<std::string, std::string>> m;
	std::string t;
	readText(s_userDir + "WarpzoneSync.ini", t);
	size_t pos = 0;
	while (pos < t.size())
	{
		size_t nl = t.find('\n', pos);
		std::string line = t.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
		pos = nl == std::string::npos ? t.size() : nl + 1;
		char k[160], a[40], b[40];
		if (std::sscanf(line.c_str(), "%159s %39s %39s", k, a, b) == 3)
			m[k] = std::make_pair(std::string(a), std::string(b));
	}
	return m;
}

static void writeSyncState(const std::map<std::string, std::pair<std::string, std::string>> &m)
{
	std::string t;
	for (const auto &e : m)
		t += e.first + " " + e.second.first + " " + e.second.second + "\n";
	writeText(s_userDir + "WarpzoneSync.ini", t);
}

static json storeValue(const char *key)
{
	return parse(takeString(wz_sync_get(s_account.c_str(), GAME, key)));
}

/// fromStore: also take what the account's store has (after a fetch: at start); else only
/// send what changed here (quit, match end)
static void syncSettings(Bool fromStore)
{
	auto state = readSyncState();
	Bool progress = FALSE, settings = FALSE;
	for (const SyncItem &it : syncItems())
	{
		json local = localValue(it);
		json stored = storeValue(it.key);
		const auto st = state.count(it.key) ? state[it.key] : std::make_pair(std::string("?"), std::string("?"));
		const Bool localChanged = hashOf(local) != st.first;
		const Bool storeChanged = !stored.is_null() && hashOf(stored) != st.second;
		json send;	// what goes to the account
		if (fromStore && storeChanged)
		{
			json take = stored;
			if (it.kind == SYNC_PROGRESS && localChanged && !local.is_null())
				take = mergeProgress(local, stored);
			if (applyValue(it, take))
			{
				wzlog("sync: %s from the account (%s)", it.key, it.file.c_str());
				if (it.kind == SYNC_OPTIONS)
					s_optionsApplied = true;
			}
			local = localValue(it);
			if (hashOf(local) != hashOf(stored) && !local.is_null())
				send = local;	// merged progress, or keys the account did not have yet
		}
		else if (localChanged && !local.is_null())
			send = local;
		if (!send.is_null())
		{
			const int queue = it.kind == SYNC_PROGRESS ? 0 : 1;
			if (wz_sync_set(s_account.c_str(), GAME, it.key, send.dump().c_str(), queue) == 0)
			{
				wzlog("sync: %s to the account", it.key);
				stored = send;
				(it.kind == SYNC_PROGRESS ? progress : settings) = TRUE;
			}
			else
				wzlog("sync: %s: %s", it.key, wz_last_error());
		}
		state[it.key] = std::make_pair(hashOf(local), hashOf(stored.is_null() ? json() : stored));
	}
	writeSyncState(state);
	if (progress)
	{
		// progress is uploaded without asking, like the saves (the player's own stats)
		std::string r = takeString(wz_sync_upload(s_account.c_str(), GAME, nullptr));
		wzlog("sync: progress %s", r.empty() ? "queued (offline)" : "sent");
	}
	else if (settings)
	{
		std::string r = takeString(wz_sync_flush(s_account.c_str(), GAME, nullptr));
		wzlog("sync: settings %s", r.empty() ? "queued (offline)" : "sent");
	}
}

// ---- init ---------------------------------------------------------------------------

static int s_seat = 0;								// split screen: this window (1..8), 0: none
static std::vector<std::string> s_otherSeats;	// window 1: the accounts of windows 2.. (wz_set_local_players)

// a seat's account as a local id of this machine ("" if it is not here)
static std::string localAccount(const json &accounts, const std::string &a)
{
	if (a.empty())
		return std::string();
	if (accounts.is_array())
		for (const json &x : accounts)
		{
			if (!x.is_object())
				continue;
			const std::string id = x.value("id", std::string());
			std::string server;
			if (x.contains("account_id") && x["account_id"].is_number_integer())
				server = std::to_string(x["account_id"].get<long long>());
			else if (x.contains("account_id") && x["account_id"].is_string())
				server = x["account_id"].get<std::string>();
			if (a == id || (!server.empty() && a == server))
				return id;
		}
	return a == "primary" ? a : std::string();
}

static std::string accountUsername(const json &accounts, const std::string &id)
{
	if (accounts.is_array())
		for (const json &x : accounts)
			if (x.is_object() && x.value("id", std::string()) == id)
			{
				if (x.contains("username") && x["username"].is_string())
					return x["username"].get<std::string>();
				if (x.contains("pending_name") && x["pending_name"].is_string())
					return x["pending_name"].get<std::string>();
			}
	return std::string();
}

// the account per split-screen window: the launcher's party (Who plays?, seat order;
// guests are ""), else --warpzone-players in order
static std::vector<std::string> seatAccounts(const json &launch)
{
	std::vector<std::pair<long long, std::string>> v;
	json party = launch.is_object() && launch.contains("party") ? launch["party"] : json();
	if (!party.is_array() || party.empty())
	{
		const char *env = std::getenv("WARPZONE_PARTY");
		party = parse(env ? env : "");
	}
	if (party.is_array())
		for (const json &e : party)
			if (e.is_object())
			{
				long long seat = e.contains("seat") && e["seat"].is_number() ? e["seat"].get<long long>() : (long long)v.size();
				std::string a = e.contains("account") && e["account"].is_string() ? e["account"].get<std::string>() : std::string();
				v.push_back(std::make_pair(seat, a));
			}
	std::stable_sort(v.begin(), v.end(), [](const std::pair<long long, std::string> &a, const std::pair<long long, std::string> &b) { return a.first < b.first; });
	std::vector<std::string> seats;
	for (const auto &x : v)
		seats.push_back(x.second);
	if (seats.empty() && launch.is_object() && launch.contains("players") && launch["players"].is_array())
		for (const json &e : launch["players"])
			seats.push_back(e.is_string() ? e.get<std::string>() : std::string());
	return seats;
}

static void init()
{
	if (s_init)
		return;
	s_init = TRUE;
	const char *off = std::getenv("CNC_NO_WARPZONE");
	if (off && *off && std::strcmp(off, "0") != 0)
	{
		wzlog("off (CNC_NO_WARPZONE)");
		return;
	}
	// vanilla mode: the original game, no Warpzone services (WarpzoneVanilla.h)
	if (WarpzoneVanilla::active() || wz_vanilla(__argc, (const char *const *)__argv))
	{
		wzlog("off (vanilla mode)");
		return;
	}
	s_seat = WarpzoneSplit::index();
	char buf[16384];
	size_t n = wz_warp_launch_json(__argc, (const char *const *)__argv, buf, sizeof(buf));
	json launch = (n > 0 && n < sizeof(buf)) ? parse(std::string(buf, n)) : json();
	json accounts = parse(takeString(wz_accounts_list()));
	std::vector<std::string> seats = seatAccounts(launch);
	std::vector<std::string> windows;	// the local account of window 1, 2, ... ("" guest)
	for (size_t i = 0; i < seats.size(); ++i)
		windows.push_back(localAccount(accounts, seats[i]));
	if (launch.is_object())
		s_warp = launch.value("warp", false) ? TRUE : FALSE;
	// window 1 (and a game without split screen): its seat's account, else the first player, else the current one
	std::string first = !windows.empty() ? windows[0] : std::string();
	if (first.empty() && launch.is_object() && launch.contains("players") && launch["players"].is_array() && !launch["players"].empty() && launch["players"][0].is_string())
		first = launch["players"][0].get<std::string>();
	if (first.empty())
		first = takeString(wz_accounts_active());
	if (first.empty())
		first = "primary";
	if (windows.empty())
		windows.push_back(first);
	else
		windows[0] = first;
	// an account plays in one window only: a later window with the same account is a guest
	for (size_t i = 1; i < windows.size(); ++i)
		for (size_t j = 0; j < i; ++j)
			if (!windows[i].empty() && windows[i] == windows[j])
				windows[i].clear();
	if (s_seat > 1)
	{
		const std::string mine = (size_t)(s_seat - 1) < windows.size() ? windows[s_seat - 1] : std::string();
		if (mine.empty())
		{
			wzlog("split screen player %d: a guest (no account picked for this seat)", s_seat);
			return;
		}
		s_account = mine;
		s_warp = FALSE;	// player 1 owns the session
	}
	else
	{
		s_account = first;
		for (int i = 2; WarpzoneSplit::active() && i <= WarpzoneSplit::count() && (size_t)(i - 1) < windows.size(); ++i)
			if (!windows[i - 1].empty())
				s_otherSeats.push_back(windows[i - 1]);
	}
	s_username = accountUsername(accounts, s_account);
	s_enabled = TRUE;
	wzlog("account %s (%s)%s, warp %s", s_account.c_str(), s_username.empty() ? "no name yet" : s_username.c_str(),
		s_seat > 0 ? (std::string(", split screen player ") + std::to_string(s_seat)).c_str() : "", s_warp ? "on" : "off");
}

UnicodeString accountName()
{
	init();
	return s_enabled && !s_username.empty() ? wide(s_username) : UnicodeString::TheEmptyString;
}

AsciiString userDataDir(const AsciiString &legacyDir)
{
	init();
	if (!s_enabled)
		return AsciiString::TheEmptyString;
	if (!s_userDir.empty())
		return AsciiString(s_userDir.c_str());
	std::string dir = takeString(wz_accounts_save_dir(s_account.c_str(), GAME));
	if (dir.empty())
	{
		wzlog("no account folder (%s): using %s", wz_last_error(), legacyDir.str());
		s_enabled = FALSE;
		return AsciiString::TheEmptyString;
	}
	std::string legacy = legacyDir.str();
	while (!legacy.empty() && (legacy.back() == '/' || legacy.back() == '\\'))
		legacy.pop_back();
	if (!legacy.empty() && s_seat <= 1)	// the old shared folder is window 1's (the machine's player)
	{
		int r = wz_accounts_adopt_legacy_saves(s_account.c_str(), GAME, legacy.c_str());
		if (r == 1)
			wzlog("copied the saves and settings of %s", legacy.c_str());
	}
#ifdef _WIN32
	const char sep = '\\';
#else
	const char sep = '/';
#endif
	if (dir.back() != '/' && dir.back() != '\\')
		dir += sep;
	s_userDir = dir;
	s_saveDir = dir + "Save" + sep;
	if (s_seat > 1)
		WarpzoneSplit::ownAccountDir() = true;
	wzlog("user data in %s", dir.c_str());

	// the first job: fetch the account's sync data and the cloud saves
	enqueue([] {
#ifdef _WIN32
		CreateDirectoryA(s_saveDir.c_str(), nullptr);
#else
		mkdir(s_saveDir.c_str(), 0755);
#endif
		json list = parse(takeString(wz_accounts_list()));
		if (list.is_array())
			for (const json &a : list)
				if (a.is_object() && a.value("id", std::string()) == s_account && a.contains("username") && a["username"].is_string())
				{
					std::string name = a["username"].get<std::string>();
					post([name] { s_username = name; });
				}
		std::string r = takeString(wz_sync_fetch(s_account.c_str(), GAME, nullptr));
		if (r.empty())
			wzlog("sync: offline (%s)", wz_last_error());
		else if (parse(r).value("needs_prompt", false))
			wz_sync_resolve(s_account.c_str(), GAME, "newest", nullptr);	// newest wins (progress is merged in syncSettings)
		syncSettings(TRUE);
		s_settingsSynced = true;
		syncSaves();
		wzlog("sync done");
	});
	return AsciiString(s_userDir.c_str());
}

// ---- common settings (the launcher's display mode, resolution and volumes) -----------------

static json commonSettings()
{
	char buf[4096];
	size_t n = wz_settings_json(buf, sizeof(buf));
	json s = (n > 0 && n < sizeof(buf)) ? parse(std::string(buf, n)) : json();
	return s.is_object() ? s : json::object();
}

Bool commonWindowed(Bool current)
{
	init();
#ifdef __ANDROID__
	return current;	// one full-screen surface
#else
	if (!s_enabled || s_seat > 1)
		return current;	// the split-screen windows 2..8 are tiles
	json s = commonSettings();
	if (!s.contains("display") || !s["display"].is_string())
		return current;
	return s["display"].get<std::string>() == "windowed" ? TRUE : FALSE;
#endif
}

// the desktop size in pixels (primary display)
static Bool desktopSize(Int &w, Int &h)
{
#if defined(SAGE_USE_SDL3)
	SDL_DisplayID display = SDL_GetPrimaryDisplay();
	const SDL_DisplayMode *mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	if (!mode || mode->w <= 0 || mode->h <= 0)
		return FALSE;
	float density = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
	w = (Int)(mode->w * density);
	h = (Int)(mode->h * density);
	return TRUE;
#elif defined(_WIN32)
	w = GetSystemMetrics(SM_CXSCREEN);
	h = GetSystemMetrics(SM_CYSCREEN);
	return w > 0 && h > 0;
#else
	return FALSE;
#endif
}

void applyCommonSettings(OptionPreferences &prefs)
{
	init();
	if (!s_enabled || TheGlobalData == nullptr || TheGlobalData->m_headless)
		return;
	// the account's own settings from its other machines (the first job): wait a moment for them
	for (int i = 0; i < 100 && !s_settingsSynced.load(); ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	if (s_optionsApplied.exchange(false))
	{
		prefs.clear();
		prefs.loadFromIniFile();
		wzlog("options: the account's settings loaded");
	}
	if (s_seat > 1)
		return;	// the split-screen windows 2..8 are tiles of window 1's screen
	json s = commonSettings();
	json vol = s.contains("volume") && s["volume"].is_object() ? s["volume"] : json::object();
	std::string display = s.value("display", std::string("borderless"));
	std::string res = "desktop";
	Int w = 0, h = 0;
	if (s.contains("resolution") && s["resolution"].is_array() && s["resolution"].size() == 2
		&& s["resolution"][0].is_number() && s["resolution"][1].is_number())
	{
		w = s["resolution"][0].get<Int>();
		h = s["resolution"][1].get<Int>();
		if (w >= 640 && h >= 480)
			res = std::to_string(w) + "x" + std::to_string(h);
	}
	char key[160];
	snprintf(key, sizeof(key), "%s %s %.3f %.3f %.3f", display.c_str(), res.c_str(),
		vol.value("master", 1.0), vol.value("music", 0.8), vol.value("effects", 1.0));
	PreferenceMap::const_iterator it = prefs.find("WarpzoneCommonSettings");
	if (it != prefs.end() && it->second == key)
		return;	// unchanged in the launcher: the player's in-game choices stay

	char v[64];
#ifndef __ANDROID__
	if (res == "desktop" && !desktopSize(w, h))
	{
		wzlog("common settings: desktop size unknown, not applied");
		return;	// try again next start
	}
	snprintf(v, sizeof(v), "%d %d", w, h);
	prefs["Resolution"] = v;
#endif
	Int music = (Int)(wz_settings_music_gain() * 100.0f + 0.5f);
	Int effects = (Int)(wz_settings_effects_gain() * 100.0f + 0.5f);
	snprintf(v, sizeof(v), "%d", music);
	prefs["MusicVolume"] = v;
	snprintf(v, sizeof(v), "%d", effects);
	prefs["SFXVolume"] = v;
	prefs["SFX3DVolume"] = v;
	prefs["VoiceVolume"] = v;
	prefs["WarpzoneCommonSettings"] = key;
	prefs.write();
	wzlog("common settings applied: %s -> %dx%d, music %d, effects %d", key, w, h, music, effects);
}

void applyCommandLine()
{
	init();
	if (s_enabled && s_warp)
	{
		TheWritableGlobalData->m_playIntro = FALSE;
		TheWritableGlobalData->m_playSizzle = FALSE;
		TheWritableGlobalData->m_shellMapOn = FALSE;
	}
}

Bool enabled() { return s_enabled; }
Bool isWarp() { return s_enabled && s_warp; }

// ---- warp -----------------------------------------------------------------------------

static void startWarpFrom(const json &state)
{
	std::string save = (state.is_object() && state.contains("save") && state["save"].is_string()) ? state["save"].get<std::string>() : std::string();
	if (!save.empty() && fileExists(s_saveDir + save) && TheGameState->doesSaveGameExist(AsciiString(save.c_str())))
	{
		wzlog("warp: resuming %s", save.c_str());
		AvailableGameInfo info;
		info.filename = save.c_str();
		info.next = nullptr;
		info.prev = nullptr;
		Bool ok = TRUE;
		try { TheGameState->getSaveGameInfoFromFile(info.filename, &info.saveGameInfo); }
		catch (...) { ok = FALSE; }
		if (ok)
		{
			TheGameLogic->prepareNewGame(GAME_SINGLE_PLAYER, DIFFICULTY_NORMAL, 0);
			ok = TheGameState->loadGame(info) == SC_OK;
			if (!ok)
			{
				if (TheGameLogic->isInGame())
					TheGameLogic->clearGameData(FALSE);
				TheGameEngine->reset();
				TheShell->showShell(TRUE);
			}
		}
		if (ok)
			return;
		// a save this build cannot read (another platform's, or damaged): play on with a new game
		wzlog("warp: %s could not be loaded, starting a new skirmish", save.c_str());
		if (s_client)
			wz_report(s_client, "bug", "warp save could not be loaded", (std::string("save ") + save + ", " + RTS_WARPZONE_GAME_VERSION).c_str());
		s_autoStartSkirmish = TRUE;
		s_openSkirmishSetup = TRUE;
		return;
	}
	wzlog("warp: a new skirmish with the last settings");
	s_autoStartSkirmish = TRUE;
	TheShell->push("Menus/SkirmishGameOptionsMenu.wnd");
}

static void beginWarp()
{
	s_warp = TRUE;
	s_warpPending = TRUE;
	enqueue([] {
		json st = readWarpState();
		post([st] {
			s_warpPending = FALSE;
			if (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
				return;
			startWarpFrom(st);
		});
	});
}

Bool onShellReady()
{
	if (!isWarp())
		return FALSE;
	if (TheGlobalData->m_loadSaveGame.isNotEmpty() || TheGlobalData->m_loadReplayGame.isNotEmpty())
		return FALSE;
	beginWarp();
	return TRUE;
}

void warpNow()
{
	if (!s_enabled || s_warpPending)
		return;
	beginWarp();
}

Bool takeAutoStartSkirmish()
{
	Bool r = s_autoStartSkirmish;
	s_autoStartSkirmish = FALSE;
	return r;
}

static std::string currentMap()
{
	AsciiString map = TheGlobalData->m_mapName;
	if (TheGameState && TheGameState->isInSaveDirectory(map))
		map = TheGameState->getPristineMapName();
	return map.str();
}

static std::string modeName()
{
	if (TheGameLogic->isInSkirmishGame())
		return "skirmish";
	if (TheSkirmishGameInfo != nullptr && TheSkirmishGameInfo->isInGame())
		return "skirmish";
	return "campaign";
}

void onSkirmishStarted()
{
	if (!s_enabled)
		return;
	std::string map = TheSkirmishGameInfo ? TheSkirmishGameInfo->getMap().str() : "";
	enqueue([map] {
		json settings = json::object();
		settings["map"] = map;
		writeWarpState("skirmish", settings, std::string());
	});
}

Bool saveWarpGame()
{
	if (!s_enabled || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() ||
		TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInReplayGame() || TheGameLogic->isLoadingMap() ||
		TheGameLogic->isLoadingSave())
		return FALSE;
	std::string map = currentMap();
	UnicodeString desc = WarpzoneText::get("cnc-warp-save", L"Warp");
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(AsciiString(map.c_str())) : nullptr;
	if (md)
	{
		desc.concat(L": ");
		desc.concat(md->m_displayName);
	}
	SaveResult r = TheGameState->saveGame(WARP_SAVE, desc, SAVE_FILE_TYPE_NORMAL);
	if (r.saveCode != SC_OK)
	{
		wzlog("warp save failed (%d)", (int)r.saveCode);
		return FALSE;
	}
	std::string mode = modeName();
	enqueue([mode, map] {
		json settings = json::object();
		settings["map"] = map;
		writeWarpState(mode, settings, WARP_SAVE);
	});
	return TRUE;
}

void onEngineQuit()
{
	if (!s_enabled)
		return;
	if (isWarp() && !s_savedForExit)
		saveWarpGame();
	enqueue([] { syncSettings(FALSE); });	// options changed in the game, stats
	// let the uploads finish (offline they stay queued for the next start)
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		s_stop = TRUE;
	}
	s_cv.notify_all();
	for (int i = 0; i < 200 && s_busy.load() > 0; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	if (s_worker.joinable())
	{
		if (s_busy.load() > 0)
			s_worker.detach();	// still talking to a slow server: the journal keeps it
		else
			s_worker.join();
	}
	if (s_client)
	{
		WarpzoneNet::attach(nullptr, nullptr);
		wz_destroy(s_client);
		s_client = nullptr;
	}
}

// ---- saves ---------------------------------------------------------------------------

void onGameSaved(const AsciiString &filename, const AsciiString &, const UnicodeString &desc)
{
	if (!s_enabled)
		return;
	json meta = json::object();
	meta["title"] = utf8(desc);
	std::string map = currentMap();
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(AsciiString(map.c_str())) : nullptr;
	if (md)
		meta["progress"] = utf8(md->m_displayName);
	meta["playtime"] = (long long)(TheGameLogic ? TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND : 0);
	std::string name = filename.str();
	std::string m = meta.dump();
	enqueue([name, m] { putSave(name, m); });
}

void onSaveDeleted(const AsciiString &filename)
{
	if (!s_enabled)
		return;
	std::string name = filename.str();
	enqueue([name] {
		if (wz_sync_delete_blob(s_account.c_str(), GAME, name.c_str(), 1) != 0)
			wzlog("delete %s: %s", name.c_str(), wz_last_error());
		else
			wzlog("deleted %s", name.c_str());
		if (name == WARP_SAVE)
		{
			json st = readWarpState();
			if (st.is_object())
				writeWarpState(st.value("mode", std::string("skirmish")), st.contains("settings") ? st["settings"] : json(), std::string());
		}
	});
}

void onProgressChanged()
{
	if (!s_enabled)
		return;
	enqueue([] { syncSettings(FALSE); });
}

// ---- leaderboards ---------------------------------------------------------------------

void onSkirmishFinished(Bool victory, UnsignedInt frames)
{
	if (!s_enabled)
		return;
	// the game is over: warp starts a new one with the same settings next time
	std::string map = currentMap();
	enqueue([map] {
		json settings = json::object();
		settings["map"] = map;
		writeWarpState("skirmish", settings, std::string());
	});
	if (!victory || s_client == nullptr || ThePlayerList == nullptr)
		return;
	Player *me = ThePlayerList->getLocalPlayer();
	Bool hardEnemy = FALSE;
	Int humans = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p == nullptr || p->getPlayerTemplate() == nullptr || !p->getPlayerTemplate()->isPlayableSide())
			continue;
		if (p->getPlayerType() == PLAYER_HUMAN)
			++humans;
		else if (me && p->getRelationship(me->getDefaultTeam()) == ENEMIES && p->getPlayerDifficulty() == DIFFICULTY_HARD)
			hardEnemy = TRUE;
	}
	if (humans != 1)
		return;
	SkirmishBattleHonors stats;
	wz_submit_score(s_client, BOARD_WINS, (int64_t)stats.getWins(), "stock", nullptr);
	wzlog("leaderboard %s: %d", BOARD_WINS, stats.getWins());
	if (hardEnemy)
	{
		int64_t ms = (int64_t)frames * 1000 / LOGICFRAMES_PER_SECOND;
		wz_submit_score(s_client, BOARD_FASTEST, ms, "stock", nullptr);
		wzlog("leaderboard %s: %lld ms", BOARD_FASTEST, (long long)ms);
	}
}

// ---- achievements -----------------------------------------------------------------------

// The names shown on the score screen (the descriptor's [[achievements]] have the same names and
// the descriptions; the icons are packaging/warpzone/achievements/<id>.png).
struct AchievementName { const char *id; const char *key; const WideChar *english; };
static const AchievementName ACHIEVEMENT_NAMES[] = {
	{ "win-usa", "cnc-ach-win-usa", L"Stars and Stripes" },
	{ "win-china", "cnc-ach-win-china", L"Red Dragon" },
	{ "win-gla", "cnc-ach-win-gla", L"Desert Scorpion" },
	{ "win-hard", "cnc-ach-win-hard", L"No Mercy" },
	{ "win-outnumbered", "cnc-ach-win-outnumbered", L"Against All Odds" },
	{ "blitz", "cnc-ach-blitz", L"Blitzkrieg" },
	{ "win-versus", "cnc-ach-win-versus", L"Commander" },
	{ "win-ranked", "cnc-ach-win-ranked", L"Ranked Victor" },
	{ "split-screen-win", "cnc-ach-split-screen-win", L"Couch Command" },
	{ "coop-mission", "cnc-ach-coop-mission", L"Brothers in Arms" },
	{ "mission-win", "cnc-ach-mission-win", L"Field Promotion" },
	{ "campaign-usa", "cnc-ach-campaign-usa", L"Operation Liberty" },
	{ "campaign-china", "cnc-ach-campaign-china", L"The Long March" },
	{ "campaign-gla", "cnc-ach-campaign-gla", L"Scorched Earth" },
	{ "campaign-hard", "cnc-ach-campaign-hard", L"Hardened Veteran" },
	{ "challenge-win", "cnc-ach-challenge-win", L"Challenger" },
	{ "generals-challenge", "cnc-ach-generals-challenge", L"Five-Star General" },
};

static UnicodeString s_unlockedText;

Bool unlockAchievement(const char *id)
{
	if (!s_enabled || id == nullptr || resumedFromReplay() || WarpzoneSpectate::watching()
		|| (TheGameLogic && TheGameLogic->isInReplayGame()) || (TheGlobalData && TheGlobalData->m_headless))
		return FALSE;
	const int r = wz_achievement_unlock(GAME, s_account.c_str(), id);
	if (r < 0)
	{
		wzlog("achievement %s: %s", id, wz_last_error());
		return FALSE;
	}
	wzlog("achievement %s: %s", id, r == 1 ? "unlocked" : "already earned");
	if (r != 1)
		return FALSE;
	enqueue([] {
		const int left = wz_achievements_flush(GAME, nullptr);
		if (left != 0)
			wzlog("achievements: %d not sent yet (%s)", left, left < 0 ? wz_last_error() : "offline");
	});
	UnicodeString name;
	for (const AchievementName &a : ACHIEVEMENT_NAMES)
		if (std::strcmp(a.id, id) == 0)
			name = WarpzoneText::get(a.key, a.english);
	if (name.isEmpty())
		name.translate(AsciiString(id));
	if (!s_unlockedText.isEmpty())
		s_unlockedText.concat(L", ");
	s_unlockedText.concat(name);
	return TRUE;
}

UnicodeString takeUnlockedText()
{
	UnicodeString t = s_unlockedText;
	s_unlockedText.clear();
	return t;
}

// ---- warp menu --------------------------------------------------------------------------

enum { WB_RETURN, WB_RESTART, WB_SAVELOAD, WB_OPTIONS, WB_EXIT, WB_COUNT };
static GameWindow *s_buttons[WB_COUNT] = {};
static UnicodeString s_stockText[WB_COUNT];
static std::vector<GameWindow *> s_labels;
static Bool s_menuOpen = FALSE;
static Bool s_switchList = FALSE;
static json s_games;		// switchable games
static size_t s_page = 0;
static GameWinInputFunc s_oldInput = nullptr;
static GameWindow *s_menuParent = nullptr;

static void clearLabels()
{
	for (GameWindow *w : s_labels)
		TheWindowManager->winDestroy(w);
	s_labels.clear();
}

static GameWindow *addLabel(const UnicodeString &text, Int y, Int size, Bool bold, Color color)
{
	WinInstanceData inst;
	TextData td;
	inst.init();
	memset(&td, 0, sizeof(td));
	td.centered = 1;
	inst.m_style = GWS_STATIC_TEXT;
	const Int w = TheDisplay->getWidth();
	GameWindow *win = TheWindowManager->gogoGadgetStaticText(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_INPUT,
		0, y, w, size * 2, &inst, &td, nullptr, TRUE);
	if (!win)
		return nullptr;
	win->winSetFont(TheWindowManager->winFindFont("Arial", size, bold));
	win->winSetEnabledColor(0, GameMakeColor(0, 0, 0, 150));	// a dark band, no frame
	win->winSetEnabledBorderColor(0, WIN_COLOR_UNDEFINED);
	win->winSetEnabledTextColors(color, GameMakeColor(0, 0, 0, 255));
	GadgetStaticTextSetText(win, text);
	s_labels.push_back(win);
	return win;
}

static UnicodeString difficultyName(GameDifficulty d)
{
	switch (d)
	{
	case DIFFICULTY_EASY: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:EasyAI", L"Easy Army");
	case DIFFICULTY_HARD: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:HardAI", L"Hard Army");
	default: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:MediumAI", L"Medium Army");
	}
}

static void drawHeader(const UnicodeString &status)
{
	clearLabels();
	const Real scale = TheDisplay->getHeight() / 600.0f;
	Int bigSize = (Int)(14 * scale), smallSize = (Int)(10 * scale);
	if (bigSize < 14) bigSize = 14;
	if (smallSize < 10) smallSize = 10;
	Int y = (Int)(12 * scale);
	const Color gold = GameMakeColor(255, 210, 90, 255), white = GameMakeColor(235, 235, 235, 255), grey = GameMakeColor(170, 170, 170, 255);

	UnicodeString line = WarpzoneText::get("cnc-warp-title", L"WARP");
	line.concat(L"  \x00B7  ");
	line.concat(modeName() == "skirmish" ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:Skirmish", L"Skirmish") : WarpzoneText::get("cnc-warp-campaign", L"Campaign"));
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(AsciiString(currentMap().c_str())) : nullptr;
	if (md)
	{
		line.concat(L"  \x00B7  ");
		line.concat(md->m_displayName);
	}
	addLabel(line, y, bigSize, TRUE, gold);
	y += bigSize * 2;

	// a tile per player: who it is, the army, who controls it
	if (ThePlayerList)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p == nullptr || p->getPlayerTemplate() == nullptr || !p->getPlayerTemplate()->isPlayableSide())
				continue;
			UnicodeString t;
			if (p->getPlayerType() == PLAYER_HUMAN)
			{
				t = WarpzoneText::get("cnc-warp-you", L"{ $player } (you)", WarpzoneText::Arg("player", s_username.empty() ? p->getPlayerDisplayName() : wide(s_username)));
			}
			else
				t = difficultyName(p->getPlayerDifficulty());
			t.concat(L"  \x2014  ");
			t.concat(p->getPlayerTemplate()->getDisplayName());
			if (!p->isPlayerActive())
				{ t.concat(L"  "); t.concat(WarpzoneText::get("cnc-warp-defeated", L"(defeated)")); }
			addLabel(t, y, smallSize, FALSE, p->isLocalPlayer() ? white : grey);
			y += smallSize * 2;
		}
	}
	if (!status.isEmpty())
	{
		addLabel(status, y, smallSize, TRUE, gold);
		y += smallSize * 2;
	}
	addLabel(WarpzoneText::get("cnc-warp-keys", L"Esc resume  \x00B7  M map and settings  \x00B7  G switch game  \x00B7  Q quit to menu"), TheDisplay->getHeight() - smallSize * 3, smallSize, FALSE, grey);
}

static void setButton(Int i, const UnicodeString &text, Bool enabled)
{
	if (!s_buttons[i])
		return;
	GadgetButtonSetText(s_buttons[i], text);
	s_buttons[i]->winEnable(enabled);
	s_buttons[i]->winHide(FALSE);
}

static void showMainButtons()
{
	s_switchList = FALSE;
	setButton(WB_RETURN, WarpzoneText::get("cnc-warp-resume", L"RESUME"), TRUE);
	setButton(WB_RESTART, WarpzoneText::get("cnc-warp-map", L"MAP AND SETTINGS"), modeName() == "skirmish");
	setButton(WB_SAVELOAD, WarpzoneText::get("cnc-warp-switch", L"SWITCH GAME"), TRUE);
	if (s_buttons[WB_OPTIONS])
		setButton(WB_OPTIONS, s_stockText[WB_OPTIONS], BitIsSet(s_buttons[WB_OPTIONS]->winGetStatus(), WIN_STATUS_ENABLED));
	setButton(WB_EXIT, WarpzoneText::get("cnc-warp-quit", L"QUIT TO MENU"), TRUE);
}

static const Int SWITCH_SLOTS[] = { WB_RESTART, WB_SAVELOAD, WB_OPTIONS, WB_EXIT };

static void showSwitchList()
{
	s_switchList = TRUE;
	size_t count = s_games.is_array() ? s_games.size() : 0;
	const size_t perPage = count > 4 ? 3 : 4;
	if (s_page * perPage >= count)
		s_page = 0;
	for (size_t i = 0; i < 4; ++i)
	{
		Int b = SWITCH_SLOTS[i];
		size_t idx = s_page * perPage + i;
		if (count > 4 && i == 3)
			setButton(b, WarpzoneText::get("cnc-warp-more", L"MORE GAMES..."), TRUE);
		else if (idx < count)
			setButton(b, wide(s_games[idx].value("name", s_games[idx].value("id", std::string("?")))), TRUE);
		else if (s_buttons[b])
			s_buttons[b]->winHide(TRUE);
	}
	setButton(WB_RETURN, WarpzoneText::get("cnc-warp-back", L"BACK"), TRUE);
	drawHeader(count == 0 ? WarpzoneText::get("cnc-warp-no-games", L"No other Warpzone game is ready to play here yet.") : WarpzoneText::get("cnc-warp-switch-hint", L"Switch game: the running game is saved and continues next time."));
}

static void openSwitchList()
{
	char buf[65536];
	size_t n = wz_warp_switchable_json(GAME, nullptr, buf, sizeof(buf));
	json all = (n > 0 && n < sizeof(buf)) ? parse(std::string(buf, n)) : json();
	s_games = json::array();
	if (all.is_array())
		for (const json &g : all)
			if (g.is_object() && g.value("id", std::string()) != GAME)
				s_games.push_back(g);
	s_page = 0;
	showSwitchList();
}

static void switchTo(const std::string &id)
{
	saveWarpGame();
	// the warp state goes out first: the other game may run on another machine next
	json players = json::array();
	json p = json::object();
	p["account"] = s_account;
	p["device"] = "keyboard";
	p["seat"] = 0;
	players.push_back(p);
	std::string pj = players.dump();
	if (wz_warp_switch(GAME, id.c_str(), pj.c_str(), "null") != 0)
	{
		UnicodeString msg = WarpzoneText::get("cnc-warp-switch-failed", L"Could not start that game: { $error }", WarpzoneText::Arg("error", wide(wz_last_error())));
		drawHeader(msg);
		return;
	}
	wzlog("warp: switching to %s", id.c_str());
	s_savedForExit = TRUE;
	TheGameEngine->setQuitting(TRUE);
}

static WindowMsgHandledType warpMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (msg == GWM_CHAR && BitIsSet(mData2, KEY_STATE_UP))
	{
		Int b = -1;
		switch ((UnsignedByte)mData1)
		{
		case KEY_M: if (!s_switchList) b = WB_RESTART; break;
		case KEY_G: if (!s_switchList) b = WB_SAVELOAD; break;
		case KEY_Q: if (!s_switchList) b = WB_EXIT; break;
		default: break;
		}
		if (b >= 0 && s_buttons[b] && BitIsSet(s_buttons[b]->winGetStatus(), WIN_STATUS_ENABLED))
		{
			TheWindowManager->winSendSystemMsg(window, GBM_SELECTED, (WindowMsgData)s_buttons[b], s_buttons[b]->winGetWindowId());
			return MSG_HANDLED;
		}
	}
	return s_oldInput ? s_oldInput(window, msg, mData1, mData2) : MSG_IGNORED;
}

void warpMenuOpened(GameWindow *buttonReturn, GameWindow *buttonRestart, GameWindow *buttonSaveLoad,
	GameWindow *buttonOptions, GameWindow *buttonExit)
{
	if (!isWarp())
		return;
	GameWindow *b[WB_COUNT] = { buttonReturn, buttonRestart, buttonSaveLoad, buttonOptions, buttonExit };
	for (Int i = 0; i < WB_COUNT; ++i)
	{
		if (!s_menuOpen || s_buttons[i] != b[i])
			s_stockText[i] = b[i] ? b[i]->winGetText() : UnicodeString::TheEmptyString;
		s_buttons[i] = b[i];
	}
	s_menuOpen = TRUE;
	GameWindow *parent = buttonReturn ? buttonReturn->winGetParent() : nullptr;
	while (parent && parent->winGetParent())
		parent = parent->winGetParent();
	if (parent && parent != s_menuParent)
	{
		s_menuParent = parent;
		s_oldInput = parent->winGetInputFunc();
		parent->winSetInputFunc(warpMenuInput);
	}
	if (parent)
		TheWindowManager->winSetFocus(parent);
	showMainButtons();
	drawHeader(UnicodeString::TheEmptyString);
}

void warpMenuClosed()
{
	if (!s_menuOpen)
		return;
	s_menuOpen = FALSE;
	clearLabels();
	if (s_switchList)
		s_switchList = FALSE;
	// the layout is kept for the next ESC: give the stock labels back in case warp mode ends
	for (Int i = 0; i < WB_COUNT; ++i)
	{
		if (s_buttons[i] && !s_stockText[i].isEmpty())
			GadgetButtonSetText(s_buttons[i], s_stockText[i]);
		if (s_buttons[i])
			s_buttons[i]->winHide(FALSE);
	}
}

Bool warpMenuButton(Int which)
{
	if (!isWarp() || !s_menuOpen)
		return FALSE;
	if (s_switchList)
	{
		if (which == WB_RETURN)
		{
			showMainButtons();
			drawHeader(UnicodeString::TheEmptyString);
			return TRUE;
		}
		size_t count = s_games.is_array() ? s_games.size() : 0;
		const size_t perPage = count > 4 ? 3 : 4;
		for (size_t i = 0; i < 4; ++i)
		{
			if (SWITCH_SLOTS[i] != which)
				continue;
			if (count > 4 && i == 3)
			{
				++s_page;
				showSwitchList();
				return TRUE;
			}
			size_t idx = s_page * perPage + i;
			if (idx < count)
				switchTo(s_games[idx].value("id", std::string()));
			return TRUE;
		}
		return TRUE;
	}
	switch (which)
	{
	case WB_RESTART:
		// change map and settings: keep this game as the warp save, then the skirmish setup
		saveWarpGame();
		s_openSkirmishSetup = TRUE;
		TheGameLogic->quit(FALSE);
		destroyQuitMenu();
		return TRUE;
	case WB_SAVELOAD:
		openSwitchList();
		return TRUE;
	case WB_EXIT:
		// keep the game for the next warp, then the stock "quit?" question
		saveWarpGame();
		return FALSE;
	default:
		return FALSE;
	}
}

// ---- every frame -----------------------------------------------------------------------

// poll the client and dispatch its events (WarpzoneNet's first); also called by
// WarpzoneNet from the game's sockets, so online play keeps running on loading screens
static void pumpClient()
{
	static Bool busy = FALSE;
	if (s_client == nullptr || busy)
		return;
	busy = TRUE;
	wz_poll(s_client);
	wz_event e;
	while (wz_next_event(s_client, &e))
	{
		if (WarpzoneSpectate::onEvent(s_client, &e))
			continue;
		if (WarpzoneNet::onEvent(&e))
			continue;
		if (e.type == WZ_EVENT_LOGGED_IN || e.type == WZ_EVENT_REGISTERED)
		{
			char name[128];
			if (wz_username(s_client, name, sizeof(name)) > 0 && name[0])
				s_username = name;
		}
		else if (e.type == WZ_EVENT_SCORE)
			wzlog("leaderboard: %s", e.json ? e.json : "");
		else if (e.type == WZ_EVENT_ERROR && e.json && std::strstr(e.json, "\"login\"") == nullptr)
			wzlog("error: %s", e.json);
	}
	busy = FALSE;
}

void update()
{
	if (!s_enabled)
		return;
	std::deque<std::function<void()>> results;
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		results.swap(s_results);
	}
	for (auto &fn : results)
		fn();

	if (!s_clientTried && TheGameEngine && TheGlobalData && !TheGlobalData->m_headless && s_seat <= 1)
	{
		s_clientTried = TRUE;
		wz_config cfg;
		memset(&cfg, 0, sizeof(cfg));
		cfg.abi = WZ_ABI_VERSION;
		cfg.game = GAME;
		cfg.game_version = RTS_WARPZONE_GAME_VERSION;
		cfg.auto_join_matches = 1;	// ranked: the matchmaker's room (WarpzoneNet)
		s_client = (s_account == "primary") ? wz_create(&cfg) : wz_create_as(&cfg, s_account.c_str());
		if (s_client)
		{
			wz_set_presence(s_client, GAME);
			if (!s_otherSeats.empty())
			{
				// split screen: the other windows' accounts play at this machine too
				json ids = json::array();
				for (const std::string &a : s_otherSeats)
					ids.push_back(a);
				if (wz_set_local_players(s_client, ids.dump().c_str()) != 0)
					wzlog("local players: %s", wz_last_error());
			}
			WarpzoneNet::attach(s_client, pumpClient);
			// --warpzone-join / --warpzone-code / --warpzone-host from the launcher
			const int how = wz_handle_launch(s_client, __argc, (const char *const *)__argv);
			if (how != 0)
				wzlog("launch: %s", how == 1 ? "joining a room" : "host screen");
			if (how == 1 && WarpzoneSpectate::requested())
				WarpzoneSpectate::launched(s_client);	// the launcher's Watch
			else
				WarpzoneNet::launched(how);
		}
		else
			wzlog("client: %s", wz_last_error());
	}
	if (s_client)
	{
		pumpClient();
		WarpzoneSpectate::update(s_client);
	}

	// the launcher's join / host: the Online lobby from the main menu (the shell map behind
	// the main menu counts as a game: not a match)
	if (TheShell && TheShell->isShellActive() && TheGameLogic
		&& (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) && !TheGameLogic->isLoadingMap()
		&& TheShell->getScreenCount() == 1 && TheShell->isAnimFinished() && WarpzoneNet::takeOpenLobby())
	{
		WarpzoneNet::setOnline(TRUE);
		TheShell->push("Menus/LanLobbyMenu.wnd");
	}

	// the warp menu keeps the keyboard for its hotkeys (the stock menu drops the focus after opening)
	if (s_menuOpen && s_menuParent && TheWindowManager && TheWindowManager->winGetFocus() == nullptr && !s_menuParent->winIsHidden())
		TheWindowManager->winSetFocus(s_menuParent);

	// "map and settings": past the score screen (nothing was won or lost) to the skirmish setup
	if (s_openSkirmishSetup && TheShell && TheShell->isShellActive() && TheGameLogic && !TheGameLogic->isInGame()
		&& TheShell->top() != nullptr && TheShell->getScreenCount() > 1
		&& std::strstr(TheShell->top()->getFilename().str(), "ScoreScreen") != nullptr && TheShell->isAnimFinished())
	{
		TheShell->pop();
	}
	else if (s_openSkirmishSetup && TheShell && TheShell->isShellActive() && TheGameLogic && !TheGameLogic->isInGame()
		&& TheShell->top() != nullptr && TheShell->getScreenCount() == 1)
	{
		s_openSkirmishSetup = FALSE;
		TheShell->push("Menus/SkirmishGameOptionsMenu.wnd");
	}
}

#endif // RTS_HAS_WARPZONE

// ---- resume from a replay (with or without libwarpzone) -----------------------------------

static Bool s_resumedFromReplay = FALSE;
void setResumedFromReplay(Bool on) { s_resumedFromReplay = on; }
Bool resumedFromReplay() { return s_resumedFromReplay; }

} // namespace Warpzone
