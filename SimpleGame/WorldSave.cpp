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

#include "TextUtil.h"

// World save: everything the villages remember between sessions.
//
// UTF-8 text, one record per line, tab separated (names and memories may contain spaces):
//   worldsave  <version> <world seed> <villagers>    header; the save is ignored if the world changed
//   time       <scene time>                          rumor ages and belief times continue from here
//   player     <x> <y>
//   visited    <0/1 per village>
//   chest      <index>                               an opened chest
//   npc        <index> <id> <generation> <alive> <respawn left> <look> <role> <female>
//              <x> <y> <affinity> <greeted> <tone> <bark index> <asked rumor> <name>
//   memory     <index> <text>                        what a special neighbour remembers about the player
//   rumor / belief / rumorstats                      RumorSystem::Save
// Like the player save, it is written to a temp file that then replaces the old one.

const char* WorldScene::WORLD_SAVE_PATH = "save/world.txt";

namespace
{
	const int WORLD_SAVE_VERSION = 1;
	const char* const TEMP_PATH = "save/world.tmp";
}

bool WorldScene::SaveWorld() const
{
	_mkdir("save");
	{
		std::ofstream out(TEMP_PATH, std::ios::trunc | std::ios::binary);
		if (!out)
			return false;
		out << std::setprecision(9);
		out << "worldsave\t" << WORLD_SAVE_VERSION << '\t' << m_Layout.seed << '\t' << m_Npcs.size() << '\n';
		out << "time\t" << m_Time << '\n';
		out << "eventt\t" << m_EventT << '\n';
		out << "clock\t" << m_Day << '\t' << m_Clock << '\n';
		for (size_t q = 0; q < m_Quests.size(); ++q)
			if (m_Quests[q].state != QUEST_NONE)
				out << "quest\t" << m_Def.quests[q].id << '\t' << m_Quests[q].state << '\t' << m_Quests[q].progress << '\n';
		if (Alive(Me()))
			out << "player\t" << Me().x << '\t' << Me().y << '\n';
		out << "visited";
		for (unsigned char v : m_Visited)
			out << '\t' << (int)v;
		out << '\n';
		for (size_t i = 0; i < m_Chests.size(); ++i)
			if (m_Chests[i].opened)
				out << "chest\t" << i << '\n';
		for (size_t i = 0; i < m_Npcs.size(); ++i)
		{
			const Npc& n = m_Npcs[i];
			const Actor& a = m_Actors[n.actor];
			out << "npc\t" << i << '\t' << n.id << '\t' << n.generation << '\t' << (Alive(a) ? 1 : 0) << '\t'
				<< (Alive(a) ? 0.f : std::max(0.f, n.respawnT)) << '\t' << n.look << '\t' << (int)n.role << '\t' << n.female << '\t'
				<< a.x << '\t' << a.y << '\t' << n.affinity << '\t' << n.greeted << '\t' << (n.tone.empty() ? "-" : n.tone) << '\t'
				<< n.barkIndex << '\t' << n.askedRumor << '\t' << TextUtil::WideToUtf8(a.name) << '\n';
			for (const std::wstring& m : n.memories)
				out << "memory\t" << i << '\t' << TextUtil::WideToUtf8(m) << '\n';
		}
		m_Rumors.Save(out);
		for (int rid : m_PlayerRumors)
			out << "playerrumor\t" << rid << '\n';
		if (!out.good())
			return false;
	}
	if (!MoveFileExA(TEMP_PATH, WORLD_SAVE_PATH, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		std::cout << "World save failed: could not replace " << WORLD_SAVE_PATH << "\n";
		return false;
	}
	return true;
}

bool WorldScene::LoadWorld()
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(WORLD_SAVE_PATH, &ok);
	if (!ok)
		return false;
	std::stringstream lines(content);
	std::string line;
	if (!std::getline(lines, line))
		return false;
	{
		// a save from another world layout (seed or population changed) would put people in the wrong houses
		std::vector<std::string> h;
		std::stringstream hs(line);
		for (std::string f; std::getline(hs, f, '\t');)
			h.push_back(TextUtil::Trim(f));
		if (h.size() < 4 || h[0] != "worldsave" || std::atoi(h[1].c_str()) > WORLD_SAVE_VERSION ||
			std::strtoul(h[2].c_str(), nullptr, 10) != m_Layout.seed || std::atoi(h[3].c_str()) != (int)m_Npcs.size())
		{
			std::cout << "World save ignored: it belongs to a different world\n";
			return false;
		}
	}

	m_Rumors.BeginLoad();
	m_PlayerRumors.clear();
	std::vector<unsigned char> memoriesCleared(m_Npcs.size(), 0);
	while (std::getline(lines, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		std::vector<std::string> f;
		std::stringstream ls(line);
		for (std::string x; std::getline(ls, x, '\t');)
			f.push_back(x);
		if (f.empty())
			continue;
		auto I = [&](size_t i) { return i < f.size() ? std::atoi(f[i].c_str()) : 0; };
		auto F = [&](size_t i) { return i < f.size() ? (float)std::atof(f[i].c_str()) : 0.f; };
		const std::string& key = f[0];

		if (m_Rumors.LoadLine(f))
			continue;
		if (key == "time")
			m_Time = F(1);
		else if (key == "eventt")
			m_EventT = std::max(1.f, F(1));
		else if (key == "clock" && f.size() >= 3)
		{
			m_Day = std::max(1, I(1));
			m_Clock = std::min(std::max(0.f, F(2)), m_Def.dayLength - 0.01f);
		}
		else if (key == "quest" && f.size() >= 4)
		{
			const int q = m_Def.FindQuest(f[1]);
			if (q >= 0)
			{
				m_Quests[q].state = std::min(std::max(I(2), (int)QUEST_NONE), (int)QUEST_DONE);
				m_Quests[q].progress = std::max(0, I(3));
			}
		}
		else if (key == "player" && f.size() >= 3)
		{
			const float x = F(1), y = F(2);
			if (!m_World.Blocked(x, y, PLAYER_RADIUS))
			{
				Me().x = x;
				Me().y = y;
			}
		}
		else if (key == "visited")
		{
			for (size_t v = 0; v < m_Visited.size() && v + 1 < f.size(); ++v)
				m_Visited[v] = I(v + 1) != 0;
		}
		else if (key == "chest")
		{
			const int c = I(1);
			if (c >= 0 && c < (int)m_Chests.size() && !m_Chests[c].opened)
			{
				m_Chests[c].opened = true;
				++m_ChestsOpened;
				m_World.SetObjectSprite(m_Chests[c].object, m_ChestOpen);
			}
		}
		else if (key == "npc" && f.size() >= 17)
		{
			const int i = I(1);
			if (i < 0 || i >= (int)m_Npcs.size() || m_Npcs[i].id != f[2])
				continue;
			Npc& n = m_Npcs[i];
			Actor& a = m_Actors[n.actor];
			n.generation = I(3);
			const int role = I(7);
			if (!n.special && m_Ctx.atlas.Find(f[6] + "_down_idle_0") && role >= 0 && role <= (int)NpcRole::Special)
			{
				// a newcomer may have moved in since the world was generated
				n.look = f[6];
				n.role = (NpcRole)role;
				n.female = I(8) != 0;
				a.sprites = SpritesFor(n.look);
				a.name = TextUtil::Utf8ToWide(f[16]);
				SetupNpcStats(a, n.role);
			}
			const float x = F(9), y = F(10);
			if (!n.stationary && !m_World.Blocked(x, y, PLAYER_RADIUS))
			{
				a.x = x;
				a.y = y;
			}
			const int v = VillageAt(a.x, a.y);
			n.away = n.role == NpcRole::Carrier && v >= 0 && v != n.village;
			n.destVillage = n.away ? v : -1;
			n.affinity = I(11);
			n.greeted = I(12) != 0;
			n.tone = f[13] == "-" ? std::string() : f[13];
			n.barkIndex = I(14);
			n.askedRumor = I(15);
			if (I(4) == 0)
			{
				a.prog.hp = 0.f;
				a.deadT = 10.f;
				n.respawnT = std::max(1.f, F(5));
			}
		}
		else if (key == "memory" && f.size() >= 3)
		{
			const int i = I(1);
			if (i < 0 || i >= (int)m_Npcs.size())
				continue;
			if (!memoriesCleared[i])
			{
				m_Npcs[i].memories.clear();
				memoriesCleared[i] = 1;
			}
			m_Npcs[i].memories.push_back(TextUtil::Utf8ToWide(f[2]));
		}
		else if (key == "playerrumor" && f.size() >= 2)
		{
			const int rid = I(1);
			if (rid >= 0 && rid < (int)m_Rumors.All().size())
				m_PlayerRumors.push_back(rid);
		}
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
