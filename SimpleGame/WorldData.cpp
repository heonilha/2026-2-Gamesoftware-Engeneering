#include "stdafx.h"
#include "WorldData.h"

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
