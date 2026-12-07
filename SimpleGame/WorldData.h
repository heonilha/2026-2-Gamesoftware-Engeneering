#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// A named villager with authored dialogue (world.txt "special:").
struct SpecialDef
{
	std::string id;                 // speaker / dialogue id
	std::vector<std::string> looks; // sprite sets to try in order (a dedicated render first, a fallback after)
	std::string mode = "post";      // post (stays at a spot by day) | wander | carrier
	std::string post;               // hall | shop | farm | pavilion | plaza | work | house:<sprite>
};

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
	std::vector<SpecialDef> specials;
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

// Time of day (Assets/data/schedule.txt): what each kind of villager does when.
enum DayPhase { PHASE_DAWN, PHASE_MORNING, PHASE_DAY, PHASE_EVENING, PHASE_NIGHT, PHASE_COUNT };
enum Activity { ACT_WORK, ACT_PLAZA, ACT_HOME, ACT_WANDER, ACT_VISIT, ACT_COUNT };

struct RoutineDef
{
	std::string role;                       // farmer, fisher, ... or "default"
	float bedFrom = 21.f, bedTo = 22.5f;    // each villager picks a bedtime in this range (hours)
	float wakeFrom = 5.5f, wakeTo = 7.f;
	bool sleeps = true;                     // guards keep watch all night
	float weights[PHASE_COUNT][ACT_COUNT] = {};
};

// A favour a special villager asks of the player (Assets/data/quests.txt).
struct QuestDef
{
	std::string id;
	std::string giver;                      // special npc id
	std::string kind;                       // hunt | bring | deliver | reputation
	std::string target;                     // monster id / "any" / item id / npc id / -
	std::string village;                    // hunt: around this village; reputation: in this village
	int count = 1;
	std::string prereq;                    // another quest that must be done first
	int gold = 0, exp = 0, affinity = 0;
	std::string item;
	int itemCount = 0;
	std::string rumor = "favor";            // the story the village tells once it is done
	std::wstring title, offer, progress, done;
};

struct WorldDef
{
	std::string id = "haetsal";             // save key: "heonilha:<id>"
	float dayLength = 720.f;                // real seconds per in-game day
	float startHour = 8.f;
	std::vector<RoutineDef> routines;
	std::vector<QuestDef> quests;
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
	bool LoadRoutines(const std::string& path);
	bool LoadQuests(const std::string& path);
	int Find(const std::string& id) const;
	const RoutineDef& Routine(const std::string& role) const;
	int FindQuest(const std::string& id) const;
};
