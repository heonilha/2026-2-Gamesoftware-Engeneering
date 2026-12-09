#include "stdafx.h"
#include "WorldScene.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <direct.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "SaveData.h"
#include "TextUtil.h"

// World save: this world's block inside save/save.json (see SaveData.h), under "worlds" /
// "heonilha:<world id>". Everything the villages remember between sessions:
//   { "version": 1, "seed", "villagers",          the block is ignored if the world changed
//     "time", "event_t", "clock": {"day", "seconds"},
//     "player_pos": [x, y], "visited": [0/1 per village], "chests": [opened chest indices],
//     "quests": {"<quest id>": {"state": "active|ready|done", "progress": n}},
//     "npcs": [{"id", "generation", "alive", "respawn", "look", "role", "female", "x", "y",
//               "affinity", "greeted", "tone", "bark", "asked_rumor", "name", "memories": [..],
//               "level", "exp", "attr": [str, dex, vit, luk], "hunt_kills", "surpassed"}],
//     "rumors": RumorSystem::SaveJson, "player_rumors": [rumor ids] }
// Villager entries are by position (their index in the world). Before format 2 this lived in
// save/world.txt as tab separated lines; MigrateLegacyWorld turns such a file into a block once.

const char* WorldScene::WORLD_SAVE_PATH = "save/world.txt";   // format 1, read only for migration

namespace
{
	const int WORLD_BLOCK_VERSION = 1;
	const char* const QUEST_STATES[] = { "none", "active", "ready", "done" };

	int QuestStateFromName(const std::string& s)
	{
		for (int i = 0; i < 4; ++i)
			if (s == QUEST_STATES[i])
				return i;
		return 0;
	}

	std::vector<std::string> SplitTabs(const std::string& line)
	{
		std::vector<std::string> f;
		std::stringstream ls(line);
		for (std::string x; std::getline(ls, x, '\t');)
			f.push_back(x);
		return f;
	}

	// Format 1 (save/world.txt) -> a format 2 world block. Field positions as SaveWorld wrote them then.
	bool MigrateLegacyWorld(const std::string& text, Json& w)
	{
		std::stringstream lines(text);
		std::string line;
		if (!std::getline(lines, line))
			return false;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		std::vector<std::string> h = SplitTabs(line);
		if (h.size() < 4 || h[0] != "worldsave")
			return false;
		const int villagers = std::max(0, std::atoi(h[3].c_str()));
		w = Json::MakeObject();
		w.Set("version", WORLD_BLOCK_VERSION);
		w.Set("seed", (unsigned)std::strtoul(h[2].c_str(), nullptr, 10));
		w.Set("villagers", villagers);

		Json quests = Json::MakeObject(), visited = Json::MakeArray(), chests = Json::MakeArray();
		Json playerRumors = Json::MakeArray(), rumorList = Json::MakeArray(), beliefs = Json::MakeArray();
		std::vector<Json> npcs(villagers), memories(villagers, Json::MakeArray());
		int retellings = 0, distortions = 0;
		while (std::getline(lines, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			const std::vector<std::string> f = SplitTabs(line);
			if (f.empty())
				continue;
			auto I = [&](size_t i) { return i < f.size() ? std::atoi(f[i].c_str()) : 0; };
			auto D = [&](size_t i) { return i < f.size() ? std::atof(f[i].c_str()) : 0.0; };
			auto S = [&](size_t i) { return i < f.size() ? f[i] : std::string(); };
			const std::string& key = f[0];
			if (key == "time")
				w.Set("time", D(1));
			else if (key == "eventt")
				w.Set("event_t", D(1));
			else if (key == "clock")
			{
				Json c = Json::MakeObject();
				c.Set("day", I(1));
				c.Set("seconds", D(2));
				w.Set("clock", std::move(c));
			}
			else if (key == "quest" && f.size() >= 4)
			{
				Json q = Json::MakeObject();
				q.Set("state", QUEST_STATES[std::max(0, std::min(3, I(2)))]);
				q.Set("progress", I(3));
				quests.Set(f[1], std::move(q));
			}
			else if (key == "player" && f.size() >= 3)
			{
				Json p = Json::MakeArray();
				p.Push(D(1));
				p.Push(D(2));
				w.Set("player_pos", std::move(p));
			}
			else if (key == "visited")
				for (size_t v = 1; v < f.size(); ++v)
					visited.Push(I(v));
			else if (key == "chest")
				chests.Push(I(1));
			else if (key == "npc" && f.size() >= 17)
			{
				const int i = I(1);
				if (i < 0 || i >= villagers)
					continue;
				Json o = Json::MakeObject();
				o.Set("id", S(2));
				o.Set("generation", I(3));
				o.Set("alive", I(4) != 0);
				o.Set("respawn", D(5));
				o.Set("look", S(6));
				o.Set("role", I(7));
				o.Set("female", I(8) != 0);
				o.Set("x", D(9));
				o.Set("y", D(10));
				o.Set("affinity", I(11));
				o.Set("greeted", I(12) != 0);
				o.Set("tone", S(13) == "-" ? std::string() : S(13));
				o.Set("bark", I(14));
				o.Set("asked_rumor", I(15));
				o.Set("name", S(16));
				npcs[i] = std::move(o);
			}
			else if (key == "memory" && f.size() >= 3)
			{
				const int i = I(1);
				if (i >= 0 && i < villagers)
					memories[i].Push(S(2));
			}
			else if (key == "rumor" && f.size() >= 18)
			{
				Json o = Json::MakeObject();
				o.Set("id", I(1));
				o.Set("root", I(2));
				o.Set("type", S(3));
				o.Set("subject", I(4));
				o.Set("subject_is_player", I(5) != 0);
				o.Set("subject_known", I(6) != 0);
				o.Set("misattributed", I(7) != 0);
				o.Set("denied", I(18) != 0);
				o.Set("exaggeration", I(8));
				o.Set("origin", I(9));
				o.Set("village", I(10));
				o.Set("count", I(11));
				o.Set("born", D(12));
				o.Set("reinforced", D(13));
				o.Set("heat", D(14));
				o.Set("subject_name", S(15));
				o.Set("victim_name", S(16));
				o.Set("place", S(17));
				rumorList.Push(std::move(o));
			}
			else if (key == "belief" && f.size() >= 6)
			{
				Json row = Json::MakeArray();
				row.Push(I(1));
				row.Push(I(2));
				row.Push(D(3));
				row.Push(D(4));
				row.Push(I(5));
				beliefs.Push(std::move(row));
			}
			else if (key == "rumorstats")
			{
				retellings = I(1);
				distortions = I(2);
			}
			else if (key == "playerrumor")
				playerRumors.Push(I(1));
		}
		w.Set("visited", std::move(visited));
		w.Set("chests", std::move(chests));
		w.Set("quests", std::move(quests));
		Json npcArray = Json::MakeArray();
		for (int i = 0; i < villagers; ++i)
		{
			if (npcs[i].IsObject() && memories[i].Size() > 0)
				npcs[i].Set("memories", memories[i]);
			npcArray.Push(npcs[i]);   // null where the file had no line: that villager starts fresh
		}
		w.Set("npcs", std::move(npcArray));
		Json rumors = Json::MakeObject();
		rumors.Set("retellings", retellings);
		rumors.Set("distortions", distortions);
		rumors.Set("list", std::move(rumorList));
		rumors.Set("beliefs", std::move(beliefs));
		w.Set("rumors", std::move(rumors));
		w.Set("player_rumors", std::move(playerRumors));
		return true;
	}
}

std::string WorldScene::WorldKey() const
{
	return std::string(SaveData::CORE_NS) + ":" + m_Def.id;
}

Json WorldScene::SaveWorld() const
{
	Json w = Json::MakeObject();
	w.Set("version", WORLD_BLOCK_VERSION);
	w.Set("seed", m_Layout.seed);
	w.Set("villagers", (int)m_Npcs.size());
	w.Set("time", m_Time);
	w.Set("event_t", m_EventT);
	Json clock = Json::MakeObject();
	clock.Set("day", m_Day);
	clock.Set("seconds", m_Clock);
	w.Set("clock", std::move(clock));
	if (Alive(Me()))
	{
		Json pos = Json::MakeArray();
		pos.Push(Me().x);
		pos.Push(Me().y);
		w.Set("player_pos", std::move(pos));
	}
	Json visited = Json::MakeArray();
	for (unsigned char v : m_Visited)
		visited.Push((int)v);
	w.Set("visited", std::move(visited));
	Json chests = Json::MakeArray();
	for (size_t i = 0; i < m_Chests.size(); ++i)
		if (m_Chests[i].opened)
			chests.Push((int)i);
	w.Set("chests", std::move(chests));
	Json quests = Json::MakeObject();
	for (size_t q = 0; q < m_Quests.size(); ++q)
		if (m_Quests[q].state != QUEST_NONE)
		{
			Json e = Json::MakeObject();
			e.Set("state", QUEST_STATES[std::max(0, std::min(3, m_Quests[q].state))]);
			e.Set("progress", m_Quests[q].progress);
			quests.Set(m_Def.quests[q].id, std::move(e));
		}
	w.Set("quests", std::move(quests));
	Json npcs = Json::MakeArray();
	for (const Npc& n : m_Npcs)
	{
		const Actor& a = m_Actors[n.actor];
		Json o = Json::MakeObject();
		o.Set("id", n.id);
		o.Set("generation", n.generation);
		o.Set("alive", Alive(a));
		o.Set("respawn", Alive(a) ? 0.f : std::max(0.f, n.respawnT));
		o.Set("look", n.look);
		o.Set("role", (int)n.role);
		o.Set("female", n.female);
		o.Set("x", a.x);
		o.Set("y", a.y);
		o.Set("affinity", n.affinity);
		o.Set("greeted", n.greeted);
		o.Set("tone", n.tone);
		o.Set("bark", n.barkIndex);
		o.Set("asked_rumor", n.askedRumor);
		// what hunting made of them (WorldHunt.cpp)
		o.Set("level", a.prog.level);
		o.Set("exp", a.prog.exp);
		Json attr = Json::MakeArray();
		for (int k = 0; k < ATTR_COUNT; ++k)
			attr.Push(a.prog.attr[k]);
		o.Set("attr", std::move(attr));
		o.Set("hunt_kills", n.huntKills);
		o.Set("surpassed", n.surpassed);
		o.Set("name", TextUtil::WideToUtf8(a.name));
		Json mem = Json::MakeArray();
		for (const std::wstring& m : n.memories)
			mem.Push(TextUtil::WideToUtf8(m));
		o.Set("memories", std::move(mem));
		npcs.Push(std::move(o));
	}
	w.Set("npcs", std::move(npcs));
	w.Set("rumors", m_Rumors.SaveJson());
	Json pr = Json::MakeArray();
	for (int rid : m_PlayerRumors)
		pr.Push(rid);
	w.Set("player_rumors", std::move(pr));
	return w;
}

bool WorldScene::LoadWorld()
{
	Json block;
	if (!SaveData::LoadWorld(WorldKey(), block))
	{
		// format 1 kept the world in its own text file; the next save moves it into save.json
		bool ok = false;
		const std::string legacy = TextUtil::ReadUtf8File(WORLD_SAVE_PATH, &ok);
		if (!ok || !MigrateLegacyWorld(legacy, block))
			return false;
		std::cout << "World save: migrating " << WORLD_SAVE_PATH << " (format 1)\n";
	}
	return ApplyWorld(block);
}

bool WorldScene::ApplyWorld(const Json& w)
{
	// a save from another world layout (seed or population changed) would put people in the wrong houses
	if (w.Get("version").Int() > WORLD_BLOCK_VERSION || (uint32_t)w.Get("seed").Num() != m_Layout.seed ||
		w.Get("villagers").Int(-1) != (int)m_Npcs.size())
	{
		std::cout << "World save ignored: it belongs to a different world\n";
		return false;
	}

	m_Time = w.Get("time").Float(m_Time);
	m_EventT = std::max(1.f, w.Get("event_t").Float(m_EventT));
	const Json& clock = w.Get("clock");
	if (clock.IsObject())
	{
		m_Day = std::max(1, clock.Get("day").Int(1));
		m_Clock = std::min(std::max(0.f, clock.Get("seconds").Float(m_Clock)), m_Def.dayLength - 0.01f);
	}
	for (const auto& m : w.Get("quests").Members())
	{
		const int q = m_Def.FindQuest(m.first);
		if (q < 0)
			continue;   // a quest this build no longer has
		m_Quests[q].state = QuestStateFromName(m.second.Get("state").Str());
		m_Quests[q].progress = std::max(0, m.second.Get("progress").Int());
	}
	const Json& pos = w.Get("player_pos");
	if (pos.Size() >= 2)
	{
		const float x = pos.At(0).Float(), y = pos.At(1).Float();
		if (!m_World.Blocked(x, y, PLAYER_RADIUS))
		{
			Me().x = x;
			Me().y = y;
		}
	}
	const Json& visited = w.Get("visited");
	for (size_t v = 0; v < m_Visited.size() && v < visited.Size(); ++v)
		m_Visited[v] = visited.At(v).Int() != 0;
	for (const Json& cj : w.Get("chests").Items())
	{
		const int c = cj.Int(-1);
		if (c >= 0 && c < (int)m_Chests.size() && !m_Chests[c].opened)
		{
			m_Chests[c].opened = true;
			++m_ChestsOpened;
			m_World.SetObjectSprite(m_Chests[c].object, m_ChestOpen);
		}
	}

	const Json& npcs = w.Get("npcs");
	for (size_t i = 0; i < m_Npcs.size() && i < npcs.Size(); ++i)
	{
		const Json& o = npcs.At(i);
		if (!o.IsObject() || o.Get("id").Str() != m_Npcs[i].id)
			continue;
		Npc& n = m_Npcs[i];
		Actor& a = m_Actors[n.actor];
		n.generation = o.Get("generation").Int();
		const std::string look = o.Get("look").Str();
		const int role = o.Get("role").Int(-1);
		if (!n.special && m_Ctx.atlas.Find(look + "_down_idle_0") && role >= 0 && role <= (int)NpcRole::Special)
		{
			// a newcomer may have moved in since the world was generated
			n.look = look;
			n.role = (NpcRole)role;
			n.female = o.Get("female").Bool();
			a.sprites = SpritesFor(n.look);
			a.name = TextUtil::Utf8ToWide(o.Get("name").Str());
			SetupNpcStats(a, n.role);
		}
		const float x = o.Get("x").Float(a.x), y = o.Get("y").Float(a.y);
		if (!n.stationary && !m_World.Blocked(x, y, PLAYER_RADIUS))
		{
			a.x = x;
			a.y = y;
		}
		const int v = VillageAt(a.x, a.y);
		n.away = n.role == NpcRole::Carrier && v >= 0 && v != n.village;
		n.destVillage = n.away ? v : -1;
		n.affinity = o.Get("affinity").Int();
		n.greeted = o.Get("greeted").Bool();
		n.tone = o.Get("tone").Str();
		n.barkIndex = o.Get("bark").Int();
		n.askedRumor = o.Get("asked_rumor").Int(-1);
		const Json* attr = o.Find("attr");
		if (o.Find("level") && attr && attr->Size() == ATTR_COUNT)
		{
			// saves before the hunters keep the stats the villager was born with
			a.prog.level = std::max(1, o.Get("level").Int(1));
			a.prog.exp = std::max(0, o.Get("exp").Int());
			for (int k = 0; k < ATTR_COUNT; ++k)
				a.prog.attr[k] = std::max(0, attr->At(k).Int());
			a.prog.points = 0;
			a.prog.hp = (float)a.prog.Stats().maxHp;
			n.huntKills = o.Get("hunt_kills").Int();
			n.surpassed = o.Get("surpassed").Bool();
		}
		if (const Json* mem = o.Find("memories"))
		{
			n.memories.clear();
			for (const Json& m : mem->Items())
				n.memories.push_back(TextUtil::Utf8ToWide(m.Str()));
		}
		if (!o.Get("alive").Bool(true))
		{
			a.prog.hp = 0.f;
			a.deadT = 10.f;
			n.respawnT = std::max(1.f, o.Get("respawn").Float());
		}
	}

	m_Rumors.LoadJson(w.Get("rumors"));
	m_PlayerRumors.clear();
	for (const Json& r : w.Get("player_rumors").Items())
	{
		const int rid = r.Int(-1);
		if (rid >= 0 && rid < (int)m_Rumors.All().size())
			m_PlayerRumors.push_back(rid);
	}

	for (size_t i = 0; i < m_Npcs.size(); ++i)
		m_Rumors.SetNpc((int)i, m_Npcs[i].village, Alive(m_Actors[m_Npcs[i].actor]));
	m_Rumors.EndLoad();
	// stories the villages already knew are not "new arrivals" for the monitor
	const std::vector<Rumor>& all = m_Rumors.All();
	const int V = (int)m_Layout.villages.size();
	m_RumorArrived.assign(all.size(), std::vector<unsigned char>(V, 0));
	for (const Rumor& r : all)
		if (r.root == r.id)
			for (int v = 0; v < V; ++v)
				m_RumorArrived[r.id][v] = m_Rumors.Awareness(r.id, v) > 0.f ? 1 : 0;
	WorldView::Follow(m_Cam, Me().x, Me().y, 0.f, true);
	m_CurrentVillage = -1;   // the arrival banner shows where the player wakes up
	return true;
}

// ---------------------------------------------------------------------------
// determinism check (Replay.h): FNV-1a over the simulated state, split by subsystem
// ---------------------------------------------------------------------------
namespace
{
	struct StateHasher
	{
		uint64_t h = 1469598103934665603ull;
		void Bytes(const void* p, size_t n)
		{
			const unsigned char* b = static_cast<const unsigned char*>(p);
			for (size_t i = 0; i < n; ++i)
			{
				h ^= b[i];
				h *= 1099511628211ull;
			}
		}
		void F(float v) { Bytes(&v, sizeof v); }      // bit-exact: any drift at all shows up
		void D(double v) { Bytes(&v, sizeof v); }
		void I(long long v) { Bytes(&v, sizeof v); }
		void S(const std::string& s) { I((long long)s.size()); Bytes(s.data(), s.size()); }
	};
}

uint64_t WorldScene::StateHash(std::vector<std::pair<std::string, uint64_t>>* parts) const
{
	StateHasher actors, npcs, monsters, rumors, progress;

	for (const Actor& a : m_Actors)
	{
		actors.F(a.x);
		actors.F(a.y);
		actors.F(a.prog.hp);
		actors.I((int)a.facing);
		actors.F(a.attackT);
		actors.I(a.foe);
		actors.I(a.pkMode);
		actors.I((int)a.mind);
		actors.I(a.monTarget);
		actors.I(a.prog.gold);
		actors.I(a.prog.karma);
		actors.I(a.prog.level);
		actors.I(a.prog.exp);
	}
	for (const Npc& n : m_Npcs)
	{
		npcs.I((int)n.task);
		npcs.I(n.indoors);
		npcs.I(n.chatWith);
		npcs.F(n.goal.x);
		npcs.F(n.goal.y);
		npcs.I(n.pathIdx);
		npcs.I(n.away);
		npcs.I(n.generation);
		npcs.F(n.respawnT);
		npcs.I(n.affinity);
	}
	for (const Monster& m : m_Monsters)
	{
		monsters.F(m.x);
		monsters.F(m.y);
		monsters.F(m.hp);
		monsters.I((int)m.state);
		monsters.F(m.respawnT);
	}
	const std::vector<Rumor>& all = m_Rumors.All();
	rumors.I((long long)all.size());
	for (const Rumor& r : all)
	{
		rumors.I(r.root);
		rumors.F(r.heat);
		rumors.I(r.exaggeration);
		rumors.I(r.denied);
	}
	for (size_t i = 0; i < m_Npcs.size(); ++i)
		for (const Belief& b : m_Rumors.Beliefs((int)i))
		{
			rumors.I(b.rumor);
			rumors.F(b.belief);
		}
	progress.I(m_P.level);
	progress.I(m_P.exp);
	progress.I(m_P.gold);
	progress.F(m_P.hp);
	progress.I(m_P.karma);
	for (const InventorySlot& s : m_P.inventory)
	{
		progress.S(s.item);
		progress.I(s.count);
	}
	progress.F(m_Time);
	progress.F(m_Clock);
	progress.I(m_Day);
	for (const QuestState& q : m_Quests)
	{
		progress.I(q.state);
		progress.I(q.progress);
	}

	const std::pair<const char*, uint64_t> list[] = {
		{ "actors", actors.h }, { "npcs", npcs.h }, { "monsters", monsters.h }, { "rumors", rumors.h }, { "progress", progress.h },
	};
	StateHasher total;
	for (const auto& p : list)
	{
		total.I((long long)p.second);
		if (parts)
			parts->push_back({ p.first, p.second });
	}
	return total.h;
}
