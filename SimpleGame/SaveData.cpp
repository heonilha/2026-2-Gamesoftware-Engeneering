#include "stdafx.h"
#include "SaveData.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <direct.h>
#include <fstream>
#include <iostream>
#include <sstream>

namespace
{
	const char* SAVE_DIR = "save";
	const char* SAVE_PATH = "save/save.txt";
	const char* TEMP_PATH = "save/save.tmp";
	const int SAVE_VERSION = 1;
}

bool SaveData::Exists()
{
	return GetFileAttributesA(SAVE_PATH) != INVALID_FILE_ATTRIBUTES;
}

bool SaveData::Save(const PlayerProgress& p)
{
	_mkdir(SAVE_DIR);
	{
		std::ofstream out(TEMP_PATH, std::ios::trunc);
		if (!out)
			return false;
		out << "version " << SAVE_VERSION << "\n";
		out << "level " << p.level << "\n";
		out << "exp " << p.exp << "\n";
		out << "points " << p.points << "\n";
		out << "gold " << p.gold << "\n";
		out << "attr";
		for (int i = 0; i < ATTR_COUNT; ++i)
			out << " " << p.attr[i];
		out << "\n";
		out << "hp " << p.hp << "\n";
		out << "karma " << p.karma << "\n";
		for (const InventorySlot& s : p.inventory)
			out << "item " << s.item << " " << s.count << "\n";
		if (!out.good())
			return false;
	}
	if (!MoveFileExA(TEMP_PATH, SAVE_PATH, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		std::cout << "Save failed: could not replace " << SAVE_PATH << "\n";
		return false;
	}
	return true;
}

bool SaveData::Load(PlayerProgress& p)
{
	std::ifstream in(SAVE_PATH);
	if (!in)
		return false;

	PlayerProgress loaded;
	int version = 0;
	std::string line;
	while (std::getline(in, line))
	{
		std::istringstream ss(line);
		std::string key;
		if (!(ss >> key))
			continue;
		if (key == "version") ss >> version;
		else if (key == "level") ss >> loaded.level;
		else if (key == "exp") ss >> loaded.exp;
		else if (key == "points") ss >> loaded.points;
		else if (key == "gold") ss >> loaded.gold;
		else if (key == "hp") ss >> loaded.hp;
		else if (key == "karma") ss >> loaded.karma;
		else if (key == "attr")
		{
			for (int i = 0; i < ATTR_COUNT; ++i)
				ss >> loaded.attr[i];
		}
		else if (key == "item")
		{
			InventorySlot s;
			if (ss >> s.item >> s.count && s.count > 0)
				loaded.AddItem(s.item, s.count);
		}
	}
	if (version < 1 || version > SAVE_VERSION)
	{
		std::cout << "Save ignored: unsupported version " << version << "\n";
		return false;
	}

	loaded.level = std::max(1, std::min(99, loaded.level));
	loaded.exp = std::max(0, loaded.exp);
	loaded.points = std::max(0, loaded.points);
	loaded.gold = std::max(0, loaded.gold);
	loaded.karma = std::max(-1000, std::min(500, loaded.karma));
	const int maxHp = loaded.Stats().maxHp;
	if (loaded.hp <= 0.f || loaded.hp > maxHp)
		loaded.hp = (float)maxHp;   // saved mid-death or with stale stats: come back healthy
	p = loaded;
	return true;
}
