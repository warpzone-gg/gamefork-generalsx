// Warpzone: mods from the Warpzone mod repository (warpzone.gg).
//
// The launcher's Mods tab keeps one active mod set per game in
// <warpzone home>/mods/command-conquer-generals/active.lock.json and unpacks every
// version into <name>/<version>/files/ (descriptor [mods] install = "extract").
// At start the game mounts each active mod in the lockfile's load order
// (dependencies first): every *.big in it (any depth) over the game's own
// archives, later mods over earlier ones, and its loose Maps/ folder in the map
// lists. Works without libwarpzone (plain JSON files), also for split-screen
// players 2+ (CNC_NO_WARPZONE=1), so every process of a local game loads the
// same set. CNC_MODS=0 starts without mods.
#pragma once

#include "Common/AsciiString.h"
#include <string>
#include <vector>

namespace WarpzoneMods
{
	struct Mod
	{
		std::string name, version;
		AsciiString dir;	// .../files with a trailing separator
	};

	// Reads the active set (once). Called before the archives are mounted.
	void load();
	const std::vector<Mod> &active();
	// The lockfile hash of the active set ("" without mods): rooms carry it.
	const std::string &lockfileHash();
	// "name 1.0.0, other 2.1.0" for the main menu ("" without mods).
	std::string summary();
}
