#include "stdafx.h"
#include "WorldData.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>

#include "TextUtil.h"

namespace
{
	float F(const std::string& s) { return (float)std::atof(s.c_str()); }
	int I(const std::string& s) { return std::atoi(s.c_str()); }

	std::vector<std::string> List(const std::string& v)
	{
		std::vector<std::string> out;
		for (const std::string& p : TextUtil::Split(v, ','))
		{
			const std::string t = TextUtil::Trim(p);
			if (!t.empty())
				out.push_back(t);
		}
		return out;
	}
}

int WorldDef::Find(const std::string& id) const
{
	for (size_t i = 0; i < villages.size(); ++i)
		if (villages[i].id == id)
			return (int)i;
	return -1;
}

bool WorldDef::Load(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
	{
		std::cout << "World data missing: " << path << "\n";
		return false;
	}
	villages.clear();
	roads.clear();
	std::vector<std::pair<std::string, std::string>> roadIds;

	std::stringstream lines(content);
	std::string raw, type, id;
	while (std::getline(lines, raw))
	{
		const std::string line = TextUtil::Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			std::istringstream head(line.substr(1, line.size() - 2));
			type.clear();
			id.clear();
			head >> type >> id;
			if (type == "village")
			{
				villages.push_back(VillageDef());
				villages.back().id = id;
			}
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));

		if (type == "world")
		{
			if (key == "size") size = I(v);
			else if (key == "id") id = v;
			else if (key == "day_length") dayLength = std::max(60.f, F(v));
			else if (key == "start_hour") startHour = F(v);
			else if (key == "seed") seed = (uint32_t)std::strtoul(v.c_str(), nullptr, 10);
			else if (key == "residents") residents = I(v);
			else if (key == "npc_respawn") npcRespawn = F(v);
			else if (key == "monster_respawn") monsterRespawn = F(v);
			else if (key == "road")
			{
				const std::vector<std::string> p = TextUtil::Split(v, '|');
				if (p.size() == 2)
					roadIds.push_back({ TextUtil::Trim(p[0]), TextUtil::Trim(p[1]) });
			}
		}
		else if (type == "village" && !villages.empty())
		{
			VillageDef& d = villages.back();
			if (key == "name") d.name = TextUtil::Utf8ToWide(v);
			else if (key == "desc") d.desc = TextUtil::Utf8ToWide(v);
			else if (key == "center")
			{
				std::istringstream s(v);
				s >> d.cx >> d.cy;
			}
			else if (key == "radius") d.radius = F(v);
			else if (key == "theme") d.theme = v;
			else if (key == "houses") d.houses = List(v);
			else if (key == "looks") d.looks = List(v);
			else if (key == "carriers") d.carriers = I(v);
			else if (key == "guards") d.guards = I(v);
			else if (key == "gossip") d.gossip = F(v);
			else if (key == "distort") d.distort = F(v);
			else if (key == "memory") d.memory = F(v);
			else if (key == "safety") d.safety = F(v);
			else if (key == "cheer") d.cheer = F(v);
			else if (key == "trust") d.trust = F(v);
			else if (key == "special")
			{
				// special: id | look[,fallback] | mode | post
				const std::vector<std::string> p = TextUtil::Split(v, '|');
				if (p.size() >= 2)
				{
					SpecialDef s;
					s.id = TextUtil::Trim(p[0]);
					s.looks = List(p[1]);
					if (p.size() > 2) s.mode = TextUtil::Trim(p[2]);
					if (p.size() > 3) s.post = TextUtil::Trim(p[3]);
					d.specials.push_back(s);
				}
			}
		}
	}
	for (const auto& r : roadIds)
	{
		const int a = Find(r.first), b = Find(r.second);
		if (a >= 0 && b >= 0 && a != b)
			roads.push_back({ a, b });
	}
	return !villages.empty();
}

bool WorldDef::LoadEvents(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
		return false;
	events.clear();
	std::stringstream lines(content);
	std::string raw, type, id;
	while (std::getline(lines, raw))
	{
		const std::string line = TextUtil::Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			std::istringstream head(line.substr(1, line.size() - 2));
			type.clear();
			id.clear();
			head >> type >> id;
			if (type == "event" && !id.empty())
			{
				events.push_back(VillageEventDef());
				events.back().id = id;
			}
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos || type != "event" || events.empty())
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));
		VillageEventDef& e = events.back();
		if (key == "name") e.name = TextUtil::Utf8ToWide(v);
		else if (key == "rumor") e.rumor = v;
		else if (key == "weight") e.weight = F(v);
		else if (key == "raid_count") e.raidCount = I(v);
		else if (key == "themes") e.themes = List(v);
		else if (key == "toast") e.toast = TextUtil::Utf8ToWide(v);
		else if (key == "line") e.line = TextUtil::Utf8ToWide(v);
	}
	return !events.empty();
}

const RoutineDef& WorldDef::Routine(const std::string& role) const
{
	static const RoutineDef fallback;
	const RoutineDef* def = nullptr;
	for (const RoutineDef& r : routines)
	{
		if (r.role == role)
			return r;
		if (r.role == "default")
			def = &r;
	}
	return def ? *def : fallback;
}

int WorldDef::FindQuest(const std::string& qid) const
{
	for (size_t i = 0; i < quests.size(); ++i)
		if (quests[i].id == qid)
			return (int)i;
	return -1;
}

bool WorldDef::LoadRoutines(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
		return false;
	routines.clear();
	static const char* const PHASES[PHASE_COUNT] = { "dawn", "morning", "day", "evening", "night" };
	static const char* const ACTS[ACT_COUNT] = { "work", "plaza", "home", "wander", "visit" };
	std::stringstream lines(content);
	std::string raw, type, rid;
	while (std::getline(lines, raw))
	{
		const std::string line = TextUtil::Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			std::istringstream head(line.substr(1, line.size() - 2));
			type.clear();
			rid.clear();
			head >> type >> rid;
			if (type == "role" && !rid.empty())
			{
				routines.push_back(RoutineDef());
				routines.back().role = rid;
			}
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos || type != "role" || routines.empty())
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));
		RoutineDef& r = routines.back();
		if (key == "bed" || key == "wake")
		{
			std::istringstream s(v);
			float a = 0.f, b = 0.f;
			s >> a >> b;
			if (b < a)
				b = a;
			(key == "bed" ? r.bedFrom : r.wakeFrom) = a;
			(key == "bed" ? r.bedTo : r.wakeTo) = b;
		}
		else if (key == "sleeps")
			r.sleeps = v == "true";
		else
		{
			for (int ph = 0; ph < PHASE_COUNT; ++ph)
			{
				if (key != PHASES[ph])
					continue;
				// "work 0.5, plaza 0.2, ..."
				for (const std::string& part : List(v))
				{
					std::istringstream s(part);
					std::string act;
					float w = 0.f;
					s >> act >> w;
					for (int a = 0; a < ACT_COUNT; ++a)
						if (act == ACTS[a])
							r.weights[ph][a] = std::max(0.f, w);
				}
			}
		}
	}
	return !routines.empty();
}

bool WorldDef::LoadQuests(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
		return false;
	quests.clear();
	std::stringstream lines(content);
	std::string raw, type, qid;
	while (std::getline(lines, raw))
	{
		const std::string line = TextUtil::Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			std::istringstream head(line.substr(1, line.size() - 2));
			type.clear();
			qid.clear();
			head >> type >> qid;
			if (type == "quest" && !qid.empty())
			{
				quests.push_back(QuestDef());
				quests.back().id = qid;
			}
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos || type != "quest" || quests.empty())
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));
		QuestDef& q = quests.back();
		if (key == "giver") q.giver = v;
		else if (key == "kind") q.kind = v;
		else if (key == "target") q.target = v;
		else if (key == "village") q.village = v;
		else if (key == "count") q.count = std::max(1, I(v));
		else if (key == "requires") q.prereq = v;
		else if (key == "reward_gold") q.gold = I(v);
		else if (key == "reward_exp") q.exp = I(v);
		else if (key == "affinity") q.affinity = I(v);
		else if (key == "reward_item")
		{
			const std::vector<std::string> p = TextUtil::Split(v, '|');
			if (!p.empty()) q.item = TextUtil::Trim(p[0]);
			q.itemCount = p.size() > 1 ? std::max(1, I(p[1])) : 1;
		}
		else if (key == "rumor") q.rumor = v;
		else if (key == "title") q.title = TextUtil::Utf8ToWide(v);
		else if (key == "offer") q.offer = TextUtil::Utf8ToWide(v);
		else if (key == "progress") q.progress = TextUtil::Utf8ToWide(v);
		else if (key == "done") q.done = TextUtil::Utf8ToWide(v);
	}
	return !quests.empty();
}
