#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// One of the five villages (Assets/data/world.txt).
struct VillageDef
{
	std::string id;
	std::wstring name;
	std::wstring desc;
	float cx = 0.f, cy = 0.f;       // plaza center (tiles)
	float radius = 16.f;            // safe zone / village boundary
	std::string theme = "farm";     // farm | forest | lake | market | stone
	std::vector<std::string> houses;
	std::vector<std::string> looks; // villager looks (Blender render ids)
	int carriers = 1;
	int guards = 2;
	// rumor personality
	float gossip = 0.5f;            // how often residents chat (0..1)
	float distort = 0.3f;           // exaggeration / misattribution chance (0..1)
	float memory = 1.f;             // rumor half-life multiplier
	// baseline mood (0..100)
	float safety = 70.f;
	float cheer = 60.f;
	float trust = 50.f;
};

struct VillageEventDef
{
	std::string id;
	std::wstring name;
	std::string rumor;
	float weight = 1.f;
	int raidCount = 0;
	std::vector<std::string> themes;
	std::wstring toast;
	std::wstring line;
};

struct WorldDef
{
	int size = 288;
	uint32_t seed = 20261021u;
	int residents = 20;             // NPCs per village (special NPCs included)
	float npcRespawn = 180.f;       // seconds before a newcomer replaces a dead villager
	float monsterRespawn = 4.f;
	std::vector<VillageDef> villages;
	std::vector<std::pair<int, int>> roads;   // village index pairs
	std::vector<VillageEventDef> events;

	bool Load(const std::string& path);
	bool LoadEvents(const std::string& path);
	int Find(const std::string& id) const;
};
