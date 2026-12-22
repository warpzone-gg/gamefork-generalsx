/*
 * Windows start program for GeneralsX (the open-source Command & Conquer:
 * Generals engine), the counterpart of packaging/linux/cnc-generals.
 *
 * Game files come from the Warpzone launcher (WARPZONE_DATA_ZEROHOUR, or
 * WARPZONE_DATA_GENERALS with --game generals), from --data <folder>, or from
 * the last folder used (%APPDATA%\cnc-generals\data-<game>). The engine runs
 * with the game folder as working directory, as the original did, and finds
 * the original's Miles and Bink DLLs there (the folder goes first on PATH).
 * Settings, saves and replays are where the original keeps them
 * (Documents\Command and Conquer Generals Zero Hour Data).
 *
 * A crash (exit code that is not 0) is reported to the developers, without
 * anything personal; CNC_NO_REPORT=1 turns that off.
 *
 * Build: scripts/warpzone/package-windows.sh (mingw-w64, static).
 */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define P 4096
static wchar_t here[P], home[P], data[P], other[P], version[64];
static const wchar_t *title = L"Command & Conquer: Generals - Zero Hour (GeneralsX)";

static void say(const wchar_t *msg)
{
	MessageBoxW(NULL, msg, title, MB_OK | MB_ICONERROR);
}

static int isdir(const wchar_t *p)
{
	DWORD a = GetFileAttributesW(p);
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int exists(const wchar_t *p)
{
	return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static void readline(const wchar_t *path, wchar_t *out, size_t n)
{
	out[0] = 0;
	FILE *f = _wfopen(path, L"rb");
	if (!f)
		return;
	char buf[P];
	size_t len = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[len] = 0;
	buf[strcspn(buf, "\r\n")] = 0;
	MultiByteToWideChar(CP_UTF8, 0, buf, -1, out, (int)n);
	out[n - 1] = 0;
}

static void writeline(const wchar_t *path, const wchar_t *s)
{
	char buf[P * 3];
	WideCharToMultiByte(CP_UTF8, 0, s, -1, buf, sizeof buf, NULL, NULL);
	FILE *f = _wfopen(path, L"wb");
	if (!f)
		return;
	fprintf(f, "%s\n", buf);
	fclose(f);
}

/* append arg to cmd with Windows quoting rules */
static void addarg(wchar_t *cmd, size_t n, const wchar_t *a)
{
	size_t l = wcslen(cmd);
	if (l && l + 1 < n)
		cmd[l++] = L' ';
	if (l + 1 < n)
		cmd[l++] = L'"';
	for (const wchar_t *p = a; *p && l + 3 < n; p++) {
		size_t bs = 0;
		while (*p == L'\\') {
			bs++;
			p++;
		}
		if (!*p || *p == L'"') {
			for (size_t i = 0; i < bs * 2 + (*p == L'"') && l + 2 < n; i++)
				cmd[l++] = L'\\';
			if (!*p)
				break;
			cmd[l++] = L'"';
		} else {
			for (size_t i = 0; i < bs && l + 2 < n; i++)
				cmd[l++] = L'\\';
			cmd[l++] = *p;
		}
	}
	if (l + 1 < n)
		cmd[l++] = L'"';
	cmd[l] = 0;
}

static void report(DWORD rc, DWORD secs, const wchar_t *game)
{
	wchar_t v[16];
	if (GetEnvironmentVariableW(L"CNC_NO_REPORT", v, 16) && !wcscmp(v, L"1"))
		return;
	char body[2048], ver[64], g[32];
	WideCharToMultiByte(CP_UTF8, 0, version, -1, ver, sizeof ver, NULL, NULL);
	WideCharToMultiByte(CP_UTF8, 0, game, -1, g, sizeof g, NULL, NULL);
	snprintf(body, sizeof body,
		"{\"game\":\"command-conquer-generals\",\"kind\":\"crash\","
		"\"title\":\"%s crash on Windows (exit 0x%08lx)\","
		"\"detail\":\"exit code 0x%08lx after %lus, windows, %s\","
		"\"version\":\"%s\",\"client\":\"cnc-generals windows\"}",
		strcmp(g, "generals") ? "GeneralsXZH" : "GeneralsX", (unsigned long)rc, (unsigned long)rc, (unsigned long)secs, g, ver);
	HINTERNET s = WinHttpOpen(L"cnc-generals", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
	if (!s)
		return;
	WinHttpSetTimeouts(s, 5000, 5000, 5000, 5000);
	HINTERNET c = WinHttpConnect(s, L"warpzone.gg", INTERNET_DEFAULT_HTTPS_PORT, 0);
	HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", L"/api/v1/feedback", NULL,
		WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
	if (r && WinHttpSendRequest(r, L"Content-Type: application/json\r\n", (DWORD)-1, body,
		(DWORD)strlen(body), (DWORD)strlen(body), 0))
		WinHttpReceiveResponse(r, NULL);
	if (r)
		WinHttpCloseHandle(r);
	if (c)
		WinHttpCloseHandle(c);
	WinHttpCloseHandle(s);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
	(void)inst; (void)prev; (void)cmdline; (void)show;
	int argc;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	static wchar_t cmd[32768], path[P], buf[P];

	GetModuleFileNameW(NULL, here, P);
	wchar_t *slash = wcsrchr(here, L'\\');
	if (slash)
		*slash = 0;
	_snwprintf(path, P, L"%ls\\VERSION", here);
	readline(path, version, 64);

	if (!GetEnvironmentVariableW(L"APPDATA", buf, P))
		wcscpy(buf, here);
	_snwprintf(home, P, L"%ls\\cnc-generals", buf);
	CreateDirectoryW(home, NULL);

	const wchar_t *game = L"zh", *bin = L"GeneralsXZH.exe", *sig = L"INIZH.big";
	const wchar_t *env = L"WARPZONE_DATA_ZEROHOUR";
	data[0] = 0;
	/* --game, --data and --split <players> (split screen) are ours; the rest goes to the engine (it reads --warpzone-* itself) */
	static wchar_t extra[32768], again[32768];	/* again: the arguments for a split screen restart */
	extra[0] = 0;
	again[0] = 0;
	int players = 1, dropping = 0;
	int bot = 0;	/* -botMatch: a headless AI-vs-AI match (exit 0 decided, 1 bad arguments, 2 time limit) */
	for (int i = 1; i < argc; i++) {
		if (!wcscmp(argv[i], L"--game") && i + 1 < argc) {
			if (!wcscmp(argv[++i], L"generals")) {
				game = L"generals"; bin = L"GeneralsX.exe"; sig = L"INI.big";
				env = L"WARPZONE_DATA_GENERALS";
				title = L"Command & Conquer: Generals (GeneralsX)";
			}
		} else if (!wcscmp(argv[i], L"--data") && i + 1 < argc) {
			wcsncpy(data, argv[++i], P - 1);
		} else if (!wcscmp(argv[i], L"--split") && i + 1 < argc) {
			players = _wtoi(argv[++i]);
		} else {
			if (!wcscmp(argv[i], L"-botMatch"))
				bot = 1;
			addarg(extra, 32768, argv[i]);
			/* a restart keeps everything but the launcher's one-shot --warpzone-* (join, warp) */
			if (!wcscmp(argv[i], L"--warpzone-players") && i + 1 < argc) {
				addarg(again, 32768, argv[i]);
				addarg(again, 32768, argv[i + 1]);
				addarg(extra, 32768, argv[++i]);
				dropping = 0;
			} else if (!wcsncmp(argv[i], L"--warpzone-", 11)) {
				dropping = 1;
			} else if (argv[i][0] == L'-') {
				dropping = 0;
				addarg(again, 32768, argv[i]);
			} else if (!dropping) {
				addarg(again, 32768, argv[i]);
			}
		}
	}
	if (bot)
		addarg(extra, 32768, L"-headless");	/* the result goes to -botOut <file> (no console here) */
	if (!data[0])
		GetEnvironmentVariableW(env, data, P);
	_snwprintf(path, P, L"%ls\\data-%ls", home, game);
	if (!data[0])
		readline(path, data, P);
	if (!data[0] || !isdir(data)) {
		_snwprintf(buf, P, L"The game files were not found. Start the game from the Warpzone launcher "
			L"and pick your game folder (the one with %ls), or start it with --data \"C:\\path\\to\\the\\game\".", sig);
		say(buf);
		return 2;
	}
	GetFullPathNameW(data, P, buf, NULL);
	wcsncpy(data, buf, P - 1);
	_snwprintf(buf, P, L"%ls\\%ls", data, sig);
	if (!exists(buf)) {
		_snwprintf(buf, P, L"No game found in %ls (expected %ls there).", data, sig);
		say(buf);
		return 2;
	}
	writeline(path, data);

	/* game folder first on PATH: the original's mss32.dll and binkw32.dll */
	static wchar_t p[32768];
	DWORD pl = GetEnvironmentVariableW(L"PATH", p, 32768);
	static wchar_t np[32768];
	_snwprintf(np, 32768, L"%ls;%ls%ls%ls", data, here, pl ? L";" : L"", pl ? p : L"");
	SetEnvironmentVariableW(L"PATH", np);
	/* One catalog entry for both games (WarpzoneGameSwitch.h): the main menu's GENERALS /
	 * ZERO HOUR button quits with 110 / 111 and we start the other game, whose folder is
	 * `other` (only when its files are there; the engine shows the button for CNC_SWITCH_GAME). */
	other[0] = 0;
	if (!wcscmp(game, L"zh")) {
		SetEnvironmentVariableW(L"CNC_GENERALS_ZH_PATH", data);
		_snwprintf(buf, P, L"%ls\\ZH_Generals", data);
		if (!isdir(buf) && !GetEnvironmentVariableW(L"WARPZONE_DATA_GENERALS", buf, P)) {
			_snwprintf(other, P, L"%ls\\data-generals", home);
			buf[0] = 0;
			readline(other, buf, P);
		}
		if (buf[0] && isdir(buf)) {
			SetEnvironmentVariableW(L"CNC_GENERALS_PATH", buf);
			wcsncpy(other, buf, P - 1);
			_snwprintf(buf, P, L"%ls\\INI.big", other);
			if (!exists(buf))
				other[0] = 0;
		} else {
			other[0] = 0;
		}
	} else {
		SetEnvironmentVariableW(L"CNC_GENERALS_PATH", data);
		if (!GetEnvironmentVariableW(L"WARPZONE_DATA_ZEROHOUR", other, P)) {
			_snwprintf(buf, P, L"%ls\\data-zh", home);
			other[0] = 0;
			readline(buf, other, P);
		}
		_snwprintf(buf, P, L"%ls\\INIZH.big", other);
		if (!other[0] || !exists(buf))
			other[0] = 0;
	}
	SetEnvironmentVariableW(L"CNC_SWITCH_GAME", other[0] ? (wcscmp(game, L"zh") ? L"zh" : L"generals") : NULL);

	_snwprintf(path, P, L"%ls\\%ls", here, bin);
	if (players < 1 || players > 8 || bot)
		players = 1;
	DWORD rc = 0, t0 = GetTickCount();
	for (;;) {
		cmd[0] = 0;
		addarg(cmd, 32768, path);
		/* stay in the game folder (the engine would otherwise move to its own) */
		wcsncat(cmd, L" -useCwd", 32768 - wcslen(cmd) - 1);
		if (extra[0]) {
			wcsncat(cmd, L" ", 32768 - wcslen(cmd) - 1);
			wcsncat(cmd, extra, 32768 - wcslen(cmd) - 1);
		}

		/* Split screen (the main menu's SPLIT SCREEN button, or --split N): one game process
		 * per player, each a window in its own tile of the screen, joined in a LAN game on this
		 * machine (CNC_INSTANCE=i -> 127.0.0.i). The engine asks for it by quitting with exit
		 * code 100 + players (101 = back to one screen). Closing player 1 ends the session. */
		HANDLE others[8];
		int nothers = 0;
		HANDLE first = NULL;
		for (int i = players > 1 ? players : 1; i >= 1; i--) {
			wchar_t v[16];
			if (players > 1) {
				_snwprintf(v, 16, L"%d", i);
				SetEnvironmentVariableW(L"CNC_INSTANCE", v);
				_snwprintf(v, 16, L"%d/%d", i, players);
				SetEnvironmentVariableW(L"CNC_SPLIT", v);
				/* every window plays as its seat's Warpzone account (the engine picks it from the
				   launcher's party, a window without one is a guest) */
				SetEnvironmentVariableW(L"CNC_NO_WARPZONE", NULL);
			}
			STARTUPINFOW si;
			PROCESS_INFORMATION pi;
			memset(&si, 0, sizeof si);
			si.cb = sizeof si;
			static wchar_t c[32768];
			wcscpy(c, cmd);
			if (!CreateProcessW(path, c, NULL, NULL, FALSE, 0, NULL, data, &si, &pi)) {
				_snwprintf(buf, P, L"Could not start %ls (error %lu).", path, GetLastError());
				say(buf);
				for (int k = 0; k < nothers; k++)
					TerminateProcess(others[k], 0);
				return 1;
			}
			CloseHandle(pi.hThread);
			if (i == 1)
				first = pi.hProcess;
			else
				others[nothers++] = pi.hProcess;
		}
		SetEnvironmentVariableW(L"CNC_INSTANCE", NULL);
		SetEnvironmentVariableW(L"CNC_SPLIT", NULL);
		SetEnvironmentVariableW(L"CNC_NO_WARPZONE", NULL);
		WaitForSingleObject(first, INFINITE);
		rc = 0;
		GetExitCodeProcess(first, &rc);
		CloseHandle(first);
		/* player 1 left: the other players' windows close with it */
		for (int k = 0; k < nothers; k++) {
			if (WaitForSingleObject(others[k], 0) == WAIT_TIMEOUT)
				TerminateProcess(others[k], 0);
			CloseHandle(others[k]);
		}
		if (rc >= 101 && rc <= 108 && !bot) {
			players = (int)rc - 100;
			wcscpy(extra, again);
			continue;
		}
		break;
	}
	if (bot && rc <= 2)
		return (int)rc;
	if ((rc == 110 || rc == 111) && other[0]) {
		/* the other game, without the launcher's one-shot arguments (the player stays) */
		static wchar_t self[P];
		GetModuleFileNameW(NULL, self, P);
		cmd[0] = 0;
		addarg(cmd, 32768, self);
		addarg(cmd, 32768, L"--game");
		addarg(cmd, 32768, rc == 110 ? L"generals" : L"zh");
		addarg(cmd, 32768, L"--data");
		addarg(cmd, 32768, other);
		if (again[0]) {
			wcsncat(cmd, L" ", 32768 - wcslen(cmd) - 1);
			wcsncat(cmd, again, 32768 - wcslen(cmd) - 1);
		}
		SetEnvironmentVariableW(L"CNC_SWITCH_GAME", NULL);
		STARTUPINFOW si;
		PROCESS_INFORMATION pi;
		memset(&si, 0, sizeof si);
		si.cb = sizeof si;
		if (!CreateProcessW(self, cmd, NULL, NULL, FALSE, 0, NULL, here, &si, &pi))
			return 1;
		CloseHandle(pi.hThread);
		WaitForSingleObject(pi.hProcess, INFINITE);
		rc = 0;
		GetExitCodeProcess(pi.hProcess, &rc);
		CloseHandle(pi.hProcess);
		return (int)rc;
	}
	if (rc != 0) {
		report(rc, (GetTickCount() - t0) / 1000, game);
		_snwprintf(buf, P, L"The game stopped unexpectedly (exit code 0x%08lx).", (unsigned long)rc);
		say(buf);
	}
	return (int)rc;
}
