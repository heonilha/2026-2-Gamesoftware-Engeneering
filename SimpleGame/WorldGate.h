#pragma once

#include <string>
#include <vector>

// The bus stop in the hub: the way out of this world into the other students' worlds.
//
// Assets/data/worlds.txt lists the worlds the stop knows about, one per line:
//     id | name | author | exe | description | working folder (optional, default: the exe's folder)
// id is the namespaced save key ("heonilha:haetsal"); exe is a path relative to the SimpleGame
// folder (empty = not connected yet). Picking a connected world saves, starts that exe with
//     --from <this world's id> --save <absolute path of save/save.json>
// and closes this game. A world entered that way can come back the same way. See docs/INTEGRATION.md.
struct WorldEntry
{
	std::string id;
	std::wstring name, author, description;
	std::string exe;
	std::string workDir;      // where the exe runs (its assets are found from there)
	bool here = false;        // this game
	bool available = false;   // exe found on disk
};

namespace WorldGate
{
	std::vector<WorldEntry> Load(const std::string& path, const std::string& selfId);
	// starts the other world's exe; false (and nothing started) if it cannot
	bool Launch(const WorldEntry& w, const std::string& fromId);
}
