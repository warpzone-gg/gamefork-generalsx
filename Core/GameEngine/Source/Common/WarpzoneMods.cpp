// Warpzone: mods from the Warpzone mod repository. See Common/WarpzoneMods.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/WarpzoneMods.h"
#include "Common/WarpzoneVanilla.h"
#include "../../../../GeneralsMD/Code/GameEngine/Include/GameNetwork/GeneralsOnline/json.hpp" // the one copy (nlohmann), also for Generals

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

namespace WarpzoneMods
{
static const char *GAME = "command-conquer-generals";
static bool s_loaded = false;
static std::vector<Mod> s_mods;
static std::string s_hash;

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

static std::string env(const char *name)
{
	const char *v = std::getenv(name);
	return (v && *v) ? std::string(v) : std::string();
}

// warpzone_core::paths::home()
static std::string warpzoneHome()
{
	std::string h = env("WARPZONE_HOME");
	if (!h.empty())
		return h;
#ifdef _WIN32
	h = env("APPDATA");
	if (!h.empty())
		return h + "\\warpzone";
#endif
#ifdef __APPLE__
	h = env("HOME");
	if (!h.empty())
		return h + "/Library/Application Support/warpzone";
#endif
	h = env("XDG_DATA_HOME");
	if (!h.empty())
		return h + "/warpzone";
	h = env("HOME");
	if (!h.empty())
		return h + "/.local/share/warpzone";
	return ".warpzone";
}

static bool readFile(const std::string &path, std::string &out)
{
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	char buf[65536];
	size_t n;
	out.clear();
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		out.append(buf, n);
	std::fclose(f);
	return true;
}

static bool isDir(const std::string &p)
{
	struct stat st;
	return ::stat(p.c_str(), &st) == 0 && (st.st_mode & S_IFDIR);
}

// a name or version from the lockfile ends up in a path: a-z 0-9 _ - . + only
static bool safePart(const std::string &s)
{
	if (s.empty() || s.size() > 64 || s == "." || s == "..")
		return false;
	for (char c : s)
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '+'))
			return false;
	return true;
}

void load()
{
	if (s_loaded)
		return;
	s_loaded = true;
	std::string off = env("CNC_MODS");
	if (off == "0" || off == "off")
	{
		std::fprintf(stderr, "[Warpzone] mods: off (CNC_MODS=0)\n");
		return;
	}
	if (WarpzoneVanilla::active())
	{
		std::fprintf(stderr, "[Warpzone] mods: off (vanilla mode)\n");
		return;
	}
	const std::string root = warpzoneHome() + SEP + "mods" + SEP + GAME + SEP;
	std::string text;
	if (!readFile(root + "active.lock.json", text))
		return;	// no mods active
	nlohmann::json lock = nlohmann::json::parse(text, nullptr, false);
	if (!lock.is_object() || !lock.contains("mods") || !lock["mods"].is_array() || !lock.contains("order") || !lock["order"].is_array())
	{
		std::fprintf(stderr, "[Warpzone] mods: %sactive.lock.json unreadable, starting without mods\n", root.c_str());
		return;
	}
	for (const nlohmann::json &n : lock["order"])
	{
		if (!n.is_string())
			continue;
		const std::string name = n.get<std::string>();
		std::string version;
		for (const nlohmann::json &e : lock["mods"])
			if (e.is_object() && e.value("name", std::string()) == name)
				version = e.value("version", std::string());
		if (!safePart(name) || !safePart(version))
		{
			std::fprintf(stderr, "[Warpzone] mods: skipping '%s' (bad lockfile entry)\n", name.c_str());
			continue;
		}
		const std::string dir = root + name + SEP + version + SEP + "files";
		if (!isDir(dir))
		{
			std::fprintf(stderr, "[Warpzone] mods: %s %s is not installed (%s), skipping it\n", name.c_str(), version.c_str(), dir.c_str());
			continue;
		}
		Mod m;
		m.name = name;
		m.version = version;
		m.dir = AsciiString((dir + SEP).c_str());
		s_mods.push_back(m);
		std::fprintf(stderr, "[Warpzone] mods: %s %s from %s\n", name.c_str(), version.c_str(), dir.c_str());
	}
	if (!s_mods.empty())
		s_hash = lock.value("hash", std::string());
}

const std::vector<Mod> &active()
{
	return s_mods;
}

const std::string &lockfileHash()
{
	return s_hash;
}

std::string summary()
{
	std::string s;
	for (const Mod &m : s_mods)
	{
		if (!s.empty())
			s += ", ";
		s += m.name + " " + m.version;
	}
	return s;
}
}
