#include "stdafx.h"
#include "Rpg.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>

#include "TextUtil.h"

// ---------------------------------------------------------------------------
// progression formulas
// ---------------------------------------------------------------------------
DerivedStats ComputeDerived(int level, const int attr[ATTR_COUNT])
{
	const int str = attr[ATTR_STR], dex = attr[ATTR_DEX], vit = attr[ATTR_VIT], luk = attr[ATTR_LUK];
	DerivedStats d;
	d.maxHp = 60 + vit * 10 + (level - 1) * 8;
	d.attack = 4 + str * 2 + (level - 1);
	d.defense = vit * 0.8f + (level - 1) * 0.5f;
	d.attackSpeed = 1.f + dex * 0.025f;
	d.moveSpeed = 1.f + dex * 0.008f;
	d.critChance = std::min(0.75f, 0.03f + luk * 0.008f + dex * 0.004f);
	d.critDamage = 1.6f + luk * 0.01f;
	d.dropBonus = luk * 0.03f;
	return d;
}

int ExpToNext(int level)
{
	return (int)std::lround(18.0 * std::pow((double)level, 1.55));
}

float Mitigate(float damage, float defense)
{
	return damage * 100.f / (100.f + std::max(0.f, defense) * 6.f);
}

void PlayerProgress::Reset()
{
	*this = PlayerProgress();
	hp = (float)Stats().maxHp;
	inventory.push_back({ "potion", 2 });
}

int PlayerProgress::AddExp(int amount)
{
	exp += amount;
	int gained = 0;
	while (exp >= ExpToNext(level) && level < 99)
	{
		exp -= ExpToNext(level);
		++level;
		points += 3;
		++gained;
	}
	if (gained > 0)
		hp = (float)Stats().maxHp;
	return gained;
}

void PlayerProgress::AddItem(const std::string& id, int count)
{
	for (InventorySlot& s : inventory)
	{
		if (s.item == id)
		{
			s.count += count;
			return;
		}
	}
	inventory.push_back({ id, count });
}

int PlayerProgress::Count(const std::string& id) const
{
	for (const InventorySlot& s : inventory)
		if (s.item == id)
			return s.count;
	return 0;
}

bool PlayerProgress::Consume(const std::string& id)
{
	for (size_t i = 0; i < inventory.size(); ++i)
	{
		if (inventory[i].item == id && inventory[i].count > 0)
		{
			if (--inventory[i].count == 0)
				inventory.erase(inventory.begin() + i);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// data file
// ---------------------------------------------------------------------------
namespace
{
	float F(const std::string& s) { return (float)std::atof(s.c_str()); }
	int I(const std::string& s) { return std::atoi(s.c_str()); }

	bool ParseDrop(const std::string& value, DropEntry& out)
	{
		const std::vector<std::string> p = TextUtil::Split(value, '|');
		if (p.size() != 4)
			return false;
		out.item = p[0];
		out.chance = F(p[1]);
		out.minCount = I(p[2]);
		out.maxCount = std::max(out.minCount, I(p[3]));
		return true;
	}
}

bool RpgDatabase::Load(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
	{
		std::cout << "RPG data missing: " << path << "\n";
		return false;
	}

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
			if (type == "monster" && !m_Monsters.count(id))
			{
				m_Monsters[id].id = id;
				m_MonsterOrder.push_back(id);
			}
			else if (type == "item")
				m_Items[id].id = id;
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		const std::string key = TextUtil::Trim(line.substr(0, colon));
		const std::string v = TextUtil::Trim(line.substr(colon + 1));

		if (type == "monster")
		{
			MonsterDef& m = m_Monsters[id];
			if (key == "name") m.name = TextUtil::Utf8ToWide(v);
			else if (key == "sprite") m.sprite = v;
			else if (key == "kind") m.kind = v == "charger" ? MonsterKind::Charger : (v == "walker" ? MonsterKind::Walker : MonsterKind::Slime);
			else if (key == "level") m.level = I(v);
			else if (key == "hp") m.hp = F(v);
			else if (key == "attack") m.attack = F(v);
			else if (key == "defense") m.defense = F(v);
			else if (key == "exp") m.exp = I(v);
			else if (key == "speed") m.speed = F(v);
			else if (key == "aggro") m.aggro = F(v);
			else if (key == "range") m.range = F(v);
			else if (key == "windup") m.windup = F(v);
			else if (key == "attack_time") m.attackTime = F(v);
			else if (key == "dash_speed") m.dashSpeed = F(v);
			else if (key == "cooldown") m.cooldown = F(v);
			else if (key == "radius") m.radius = F(v);
			else if (key == "scale") m.scale = F(v);
			else if (key == "respawn") m.respawn = F(v);
			else if (key == "elite") m.elite = v == "true";
			else if (key == "poise") m.poise = v == "true";
			else if (key == "hp_bar") m.hpBarHeight = F(v);
			else if (key == "drop")
			{
				DropEntry d;
				if (ParseDrop(v, d))
					m.drops.push_back(d);
			}
		}
		else if (type == "item")
		{
			ItemDef& it = m_Items[id];
			if (key == "name") it.name = TextUtil::Utf8ToWide(v);
			else if (key == "desc") it.desc = TextUtil::Utf8ToWide(v);
			else if (key == "icon") it.icon = v;
			else if (key == "kind") it.kind = v == "gold" ? ItemKind::Gold : (v == "consumable" ? ItemKind::Consumable : ItemKind::Material);
			else if (key == "value") it.value = I(v);
			else if (key == "price") it.price = I(v);
		}
		else if (type == "field")
		{
			if (key == "goal_level") m_Field.goalLevel = I(v);
			else if (key == "size") m_Field.size = I(v);
			else if (key == "chests") m_Field.chests = I(v);
			else if (key == "spawn")
			{
				const std::vector<std::string> p = TextUtil::Split(v, '|');
				if (p.size() == 2)
					m_Field.population.push_back({ p[0], I(p[1]) });
			}
			else if (key == "chest_drop")
			{
				DropEntry d;
				if (ParseDrop(v, d))
					m_Field.chestDrops.push_back(d);
			}
		}
	}
	return !m_Monsters.empty() && !m_Items.empty();
}

const MonsterDef* RpgDatabase::Monster(const std::string& id) const
{
	auto it = m_Monsters.find(id);
	return it == m_Monsters.end() ? nullptr : &it->second;
}

const ItemDef* RpgDatabase::Item(const std::string& id) const
{
	auto it = m_Items.find(id);
	return it == m_Items.end() ? nullptr : &it->second;
}
