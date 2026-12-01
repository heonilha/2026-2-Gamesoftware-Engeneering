#pragma once

#include <cstdint>
#include <ostream>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Json.h"

// Rumor system: what people believe happened, spreading through the villages by word of mouth.
// Design: docs/world_design.md (section 3).
//
// The game reports facts (a murder, a monster hunt...) together with the NPCs who saw them.
// Witnesses start believing a rumor; NPCs who chat pass their hottest rumor on, sometimes
// exaggerated or pinned on the wrong person; carriers bring rumors to other villages; heat cools
// and cold rumors stop spreading but stay remembered. Each village's mood is computed from what
// its living residents believe.
//
// This class knows nothing about rendering or positions: the scene decides who saw what and
// who talks to whom. All state is plain data, so it can be saved or moved to a server as is.

struct RumorDef
{
	std::string id;
	float valence = 0.f;                 // -1 bad .. +1 good
	float heat = 1.f;                    // starting heat (0..1)
	float safety = 0.f;                  // mood change at full awareness and belief
	float cheer = 0.f;
	float trust = 0.f;                   // toward the rumor's subject (only counts for the player)
	bool exaggerates = true;
	std::vector<std::wstring> witness;   // "I saw it with my own eyes"
	std::vector<std::wstring> hearsay;   // heard it from someone
	std::vector<std::wstring> exaggerated;
	std::vector<std::wstring> unknown;   // nobody knows who did it
	std::vector<std::wstring> denied;    // rebuttal / misunderstanding version
};

class RumorDB
{
public:
	bool Load(const std::string& path);
	const RumorDef* Find(const std::string& id) const;
	// everyday small talk by mood ("calm", "lively", "uneasy", "fear") and the cold shoulder ("distrust")
	const std::vector<std::wstring>& Chatter(const std::string& mood) const;

private:
	std::unordered_map<std::string, RumorDef> m_Defs;
	std::unordered_map<std::string, std::vector<std::wstring>> m_Chatter;
};

// What the game reports.
struct RumorFact
{
	std::string type;
	int subject = -1;                    // actor index of whoever did it, -1 for nobody / a monster
	std::wstring subjectName;
	bool subjectIsPlayer = false;
	std::wstring victimName;
	std::wstring placeName;
	int village = -1;                    // where it happened, -1 out in the wilds
	int count = 1;
};

struct Rumor
{
	int id = -1;
	int root = -1;                       // the original rumor this version was retold from (itself for originals)
	const RumorDef* def = nullptr;
	RumorFact fact;                      // subject fields describe who this version blames
	bool subjectKnown = true;
	bool misattributed = false;
	bool denied = false;                 // rebuttal version: player explained it away
	int exaggeration = 0;
	int origin = -1;                     // village it started in
	double born = 0.0;
	double lastReinforced = 0.0;
	float heat = 1.f;
};

struct Belief
{
	int rumor = -1;
	float belief = 1.f;                  // 0..1
	double heardAt = 0.0;
	bool witnessed = false;
};

struct VillageMood
{
	float safety = 50.f;
	float cheer = 50.f;
	float trust = 50.f;                  // toward the player
	float buzz = 0.f;                    // how much is being whispered right now
	int alive = 0;
};

struct RumorVillage
{
	std::wstring name;
	float gossip = 0.5f;
	float distort = 0.3f;
	float memory = 1.f;
	float safety = 70.f, cheer = 60.f, trust = 50.f;
	int residents = 20;
};

// Someone the rumor mill may wrongly blame (armed adventurers).
struct RumorSuspect
{
	int actor = -1;
	std::wstring name;
	bool isPlayer = false;
};

struct RumorVillageStats
{
	int villages = 0;
	std::vector<float> awareness;   // [root * villages + village]
	std::vector<float> avgBelief;   // [root * villages + village]
	float Awareness(int root, int v) const
	{
		if (root < 0 || v < 0 || v >= villages)
			return 0.f;
		const size_t idx = (size_t)root * villages + v;
		return idx < awareness.size() ? awareness[idx] : 0.f;
	}
	float AvgBelief(int root, int v) const
	{
		if (root < 0 || v < 0 || v >= villages)
			return 0.f;
		const size_t idx = (size_t)root * villages + v;
		return idx < avgBelief.size() ? avgBelief[idx] : 0.f;
	}
};

class RumorSystem
{
public:
	static const int MAX_BELIEFS = 12;
	static constexpr float HALF_LIFE = 180.f;     // seconds, scaled by the origin village's memory

	void Init(const RumorDB* db, const std::vector<RumorVillage>& villages, int npcCount, uint32_t seed);
	void SetNpc(int npc, int village, bool alive);
	void ForgetNpc(int npc);                       // a newcomer took this resident's place
	void SetSuspects(const std::vector<RumorSuspect>& suspects) { m_Suspects = suspects; }

	// witnesses: (npc, recognized the culprit). Returns the rumor id, or -1 when nobody saw it.
	int Report(const RumorFact& fact, const std::vector<std::pair<int, bool>>& witnesses, double now);
	// The teller passes on their hottest rumor the listener does not know yet. Returns the rumor
	// version the listener now believes, or -1 when there was nothing worth telling.
	int Gossip(int teller, int listener, double now);
	// Player responses when confronted about a rumor, and player spreading rumors between NPCs.
	int Rebut(int npc, int rumor, double now);
	void Admit(int npc, int rumor, double now);
	int BlameOther(int npc, int rumor, const RumorSuspect& suspect, double now);
	bool PlayerSpread(int npc, int rumor, double now);
	bool NpcKnowsRoot(int npc, int root) const;
	void Tick(float dt, double now);

	const VillageMood& Mood(int village) const { return m_Moods[village]; }
	std::wstring MoodLabel(int village) const;
	std::string MoodKey(int village) const;        // calm / lively / uneasy / fear
	float Awareness(int root, int village) const;  // share of living residents who know any version
	float AvgBelief(int root, int village) const;
	void ComputeVillageStats(RumorVillageStats& out) const;
	const std::vector<Belief>& Beliefs(int npc) const { return m_Beliefs[npc]; }
	const std::vector<Rumor>& All() const { return m_Rumors; }
	const Rumor* Get(int id) const { return id >= 0 && id < (int)m_Rumors.size() ? &m_Rumors[id] : nullptr; }
	const Belief* Hottest(int npc) const;          // what this NPC would talk about
	const Belief* AboutActor(int npc, int actor) const;
	std::wstring Line(int npc, const Belief& b) const;
	int Village(int npc) const { return m_NpcVillage[npc]; }
	int VillageCount() const { return (int)m_Villages.size(); }
	const RumorVillage& VillageInfo(int v) const { return m_Villages[v]; }
	int Retellings() const { return m_Retellings; }
	int Distortions() const { return m_Distortions; }

	// Save game (part of the world block, see SaveData.h): {"retellings", "distortions",
	// "list": [rumor objects in id order], "beliefs": [[npc, rumor, belief, heard_at, witnessed]...]}.
	// Rumor ids are their order, so LoadJson keeps them only while they stay in sequence.
	Json SaveJson() const;
	void LoadJson(const Json& j);                       // replaces everything; then SetNpc..., EndLoad
	void EndLoad() { ComputeMoods(); }

private:
	int NewRumor(const RumorDef* def, const RumorFact& fact, int origin, double now);
	int Version(int rumor, int exaggeration, bool known, const RumorSuspect* blame, double now, bool denied = false);
	void Believe(int npc, int rumor, float belief, double now, bool witnessed, bool forceReplace = false);
	int KnownVersion(int npc, int root) const;     // index into the npc's beliefs, -1 if unknown
	void ComputeMoods();
	float Rand01();

	const RumorDB* m_DB = nullptr;
	std::vector<RumorVillage> m_Villages;
	std::vector<VillageMood> m_Moods;
	std::vector<Rumor> m_Rumors;
	std::vector<std::vector<Belief>> m_Beliefs;
	std::vector<int> m_NpcVillage;
	std::vector<unsigned char> m_NpcAlive;
	std::vector<RumorSuspect> m_Suspects;
	std::mt19937 m_Rng;
	float m_MoodT = 0.f;
	int m_Retellings = 0;
	int m_Distortions = 0;
};
