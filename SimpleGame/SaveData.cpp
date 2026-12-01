#include "stdafx.h"
#include "SaveData.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <direct.h>
#include <fstream>
#include <iostream>
#include <sstream>

#include "TextUtil.h"

const char* const SaveData::CORE_NS = "core";

namespace
{
	const char* const SAVE_DIR = "save";
	const char* const SAVE_PATH = "save/save.json";
	const char* const TEMP_PATH = "save/save.json.tmp";
	const char* const BACKUP_PATH = "save/save.json.bak";
	const char* const LEGACY_PATH = "save/save.txt";   // format 1
	const char* const FORMAT = "haetsal-save";

	enum class DocState { Missing, Ok, Corrupt, TooNew };

	bool FileExists(const char* path)
	{
		return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
	}

	Json NewDoc()
	{
		Json doc = Json::MakeObject();
		doc.Set("format", FORMAT);
		doc.Set("version", SaveData::FORMAT_VERSION);
		doc.Set("player", Json::MakeObject());
		doc.Set("worlds", Json::MakeObject());
		return doc;
	}

	// Lifts a document one version at a time up to FORMAT_VERSION. A new format adds a step here;
	// files on disk are only rewritten by the next save.
	void Upgrade(Json& doc, int from)
	{
		for (int v = from; v < SaveData::FORMAT_VERSION; ++v)
		{
			switch (v)
			{
			// case 2: (2 -> 3) e.g. rename a field in every world block
			default:
				break;
			}
		}
		doc.Set("version", SaveData::FORMAT_VERSION);
	}

	DocState ParseDoc(const char* path, Json& doc)
	{
		bool ok = false;
		const std::string text = TextUtil::ReadUtf8File(path, &ok);
		if (!ok)
			return DocState::Missing;
		std::string err;
		if (!Json::Parse(text, doc, &err) || !doc.IsObject() || doc.Get("format").Str() != FORMAT)
		{
			std::cout << "Save: " << path << " is damaged" << (err.empty() ? std::string() : " (" + err + ")") << "\n";
			return DocState::Corrupt;
		}
		const int version = doc.Get("version").Int();
		if (version > SaveData::FORMAT_VERSION)
		{
			std::cout << "Save: " << path << " was written by a newer version (" << version << ")\n";
			return DocState::TooNew;
		}
		Upgrade(doc, version);
		return DocState::Ok;
	}

	// Format 1: "key values..." lines. Read once; the next save writes save.json.
	bool LoadLegacyPlayer(PlayerProgress& loaded)
	{
		std::ifstream in(LEGACY_PATH);
		if (!in)
			return false;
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
		return version == 1;
	}

	// "core:potion" -> "potion"; ids without a namespace are ours (a hand-edited save); "" for another namespace
	std::string CoreItem(const std::string& key)
	{
		const size_t colon = key.find(':');
		if (colon == std::string::npos)
			return key;
		return key.compare(0, colon, SaveData::CORE_NS) == 0 ? key.substr(colon + 1) : std::string();
	}

	Json PlayerJson(const PlayerProgress& p, const Json& old)
	{
		Json j = old.IsObject() ? old : Json::MakeObject();   // fields added by other worlds stay
		j.Set("level", p.level);
		j.Set("exp", p.exp);
		j.Set("points", p.points);
		j.Set("gold", p.gold);
		Json attr = Json::MakeArray();
		for (int i = 0; i < ATTR_COUNT; ++i)
			attr.Push(p.attr[i]);
		j.Set("attr", std::move(attr));
		j.Set("hp", p.hp);
		j.Set("karma", p.karma);
		Json items = Json::MakeArray();
		for (const InventorySlot& s : p.inventory)
		{
			Json it = Json::MakeObject();
			it.Set("id", SaveData::Namespaced(s.item));
			it.Set("count", s.count);
			items.Push(std::move(it));
		}
		for (const Json& it : old.Get("items").Items())   // other worlds' items: not ours to drop
			if (CoreItem(it.Get("id").Str()).empty())
				items.Push(it);
		j.Set("items", std::move(items));
		return j;
	}

	void PlayerFromJson(const Json& j, PlayerProgress& out)
	{
		out.level = j.Get("level").Int(out.level);
		out.exp = j.Get("exp").Int(out.exp);
		out.points = j.Get("points").Int(out.points);
		out.gold = j.Get("gold").Int(out.gold);
		for (int i = 0; i < ATTR_COUNT; ++i)
			out.attr[i] = j.Get("attr").At(i).Int(out.attr[i]);
		out.hp = j.Get("hp").Float(out.hp);
		out.karma = j.Get("karma").Int(out.karma);
		for (const Json& it : j.Get("items").Items())
		{
			const std::string id = CoreItem(it.Get("id").Str());
			const int count = it.Get("count").Int();
			if (!id.empty() && count > 0)
				out.AddItem(id, count);
		}
	}

	void Sanitize(PlayerProgress& p)
	{
		p.level = std::max(1, std::min(99, p.level));
		p.exp = std::max(0, p.exp);
		p.points = std::max(0, p.points);
		p.gold = std::max(0, p.gold);
		p.karma = std::max(-1000, std::min(500, p.karma));
		const int maxHp = p.Stats().maxHp;
		if (p.hp <= 0.f || p.hp > maxHp)
			p.hp = (float)maxHp;   // saved mid-death or with stale stats: come back healthy
	}

	// The current document: save.json, else its backup, else the format-1 files migrated.
	DocState ReadDoc(Json& doc)
	{
		DocState st = ParseDoc(SAVE_PATH, doc);
		if (st == DocState::Ok || st == DocState::TooNew)
			return st;
		if (ParseDoc(BACKUP_PATH, doc) == DocState::Ok)
		{
			std::cout << "Save: using the backup " << BACKUP_PATH << "\n";
			return DocState::Ok;
		}
		PlayerProgress legacy;
		if (st == DocState::Missing && LoadLegacyPlayer(legacy))
		{
			doc = NewDoc();
			doc.Set("player", PlayerJson(legacy, Json()));
			doc.Set("migrated_from", "format 1 (save/save.txt, save/world.txt)");
			return DocState::Ok;
		}
		return st;
	}
}

std::string SaveData::Namespaced(const std::string& id)
{
	return id.find(':') == std::string::npos ? std::string(CORE_NS) + ":" + id : id;
}

bool SaveData::Exists()
{
	return FileExists(SAVE_PATH) || FileExists(BACKUP_PATH) || FileExists(LEGACY_PATH);
}

bool SaveData::Load(PlayerProgress& p)
{
	Json doc;
	if (ReadDoc(doc) != DocState::Ok)
		return false;
	PlayerProgress loaded;
	PlayerFromJson(doc.Get("player"), loaded);
	Sanitize(loaded);
	p = loaded;
	return true;
}

bool SaveData::LoadWorld(const std::string& worldKey, Json& out)
{
	Json doc;
	if (ReadDoc(doc) != DocState::Ok)
		return false;
	const Json* w = doc.Get("worlds").Find(worldKey);
	if (!w || !w->IsObject())
		return false;
	out = *w;
	return true;
}

bool SaveData::Save(const PlayerProgress& p, const std::string& worldKey, const Json* world)
{
	Json doc;
	const DocState st = ReadDoc(doc);
	if (st == DocState::TooNew)
	{
		std::cout << "Save skipped: not overwriting a save from a newer version\n";
		return false;
	}
	if (st != DocState::Ok)
		doc = NewDoc();

	Json player = PlayerJson(p, doc.Get("player"));
	doc.Set("player", std::move(player));
	Json worlds = doc.Get("worlds").IsObject() ? doc.Get("worlds") : Json::MakeObject();
	if (world && !worldKey.empty())
		worlds.Set(worldKey, *world);
	doc.Set("worlds", std::move(worlds));

	_mkdir(SAVE_DIR);
	{
		std::ofstream out(TEMP_PATH, std::ios::trunc | std::ios::binary);
		if (!out)
			return false;
		out << doc.Dump();
		if (!out.good())
			return false;
	}
	// keep the previous save as the backup, then swap the new one in
	if (FileExists(SAVE_PATH))
	{
		if (ReplaceFileA(SAVE_PATH, TEMP_PATH, BACKUP_PATH, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
			return true;
	}
	if (!MoveFileExA(TEMP_PATH, SAVE_PATH, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		std::cout << "Save failed: could not replace " << SAVE_PATH << "\n";
		return false;
	}
	return true;
}
