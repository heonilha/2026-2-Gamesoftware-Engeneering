#pragma once

#include <string>

#include "Json.h"
#include "Rpg.h"

// The save game: one JSON document, save/save.json (format 3).
//
//   {
//     "format": "haetsal-save",
//     "version": 2,
//     "player": { "level", "exp", "points", "gold", "attr": [..], "hp", "karma",
//                 "items": [{ "id": "heonilha:potion", "count": 3 }, ...] },
//     "worlds": {
//       "heonilha:haetsal": { ...WorldScene::SaveWorld... },
//       "<someone>:<world>": { ...kept exactly as it was... }
//     }
//   }
//
// The character is shared by every world; each world owns one block under "worlds", keyed by a
// namespaced id, so worlds made by other people can be added later without touching this one.
// Item ids are namespaced too ("heonilha:potion"); items, player fields and world blocks this build
// does not know are carried through every save untouched.
//
// Safety: written to a temp file that then replaces the save (the old one is kept as
// save.json.bak and read if the main file is damaged). A save written by a newer version is
// never overwritten. Older formats are upgraded on load: format 1 was two text files
// (save/save.txt + save/world.txt); they are read once and the next save writes save.json.
// Format 2 used the namespace "core"; format 3 renames it to "heonilha", because every student's
// game is merged into one world and "core" would clash.
namespace SaveData
{
	extern const char* const CORE_NS;     // namespace of this game's own content: the author's id, "heonilha"
	extern const char* const LEGACY_NS;   // what it was up to format 2 ("core"); renamed on load
	const int FORMAT_VERSION = 3;

	bool Exists();
	bool Load(PlayerProgress& p);   // leaves p untouched on failure
	// Writes the player and, if given, this world's block; everything else in the file is kept.
	bool Save(const PlayerProgress& p, const std::string& worldKey = std::string(), const Json* world = nullptr);
	bool LoadWorld(const std::string& worldKey, Json& out);   // false: this world was never saved

	std::string Namespaced(const std::string& id);   // "potion" -> "heonilha:potion"

	// --savecheck: migrates a format-2 save in logs/savecheck and checks the result (the real save is untouched)
	bool SelfTest();
}
