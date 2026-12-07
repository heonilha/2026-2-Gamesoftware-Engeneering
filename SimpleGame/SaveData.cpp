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

const char* const SaveData::CORE_NS = "heonilha";
const char* const SaveData::LEGACY_NS = "core";

namespace
{
	std::string s_Dir = "save";   // --savecheck points this at a scratch folder
	std::string s_Save, s_Temp, s_Backup, s_Legacy;
	void SetPaths()
	{
		s_Save = s_Dir + "/save.json";
		s_Temp = s_Dir + "/save.json.tmp";
		s_Backup = s_Dir + "/save.json.bak";
		s_Legacy = s_Dir + "/save.txt";   // format 1
	}
	struct PathInit { PathInit() { SetPaths(); } } s_PathInit;
#define SAVE_DIR s_Dir.c_str()
#define SAVE_PATH s_Save.c_str()
#define TEMP_PATH s_Temp.c_str()
#define BACKUP_PATH s_Backup.c_str()
#define LEGACY_PATH s_Legacy.c_str()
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

	std::string Renamed(const std::string& id)
	{
		const std::string old = std::string(SaveData::LEGACY_NS) + ":";
		return id.compare(0, old.size(), old) == 0 ? std::string(SaveData::CORE_NS) + ":" + id.substr(old.size()) : id;
	}

	// "core:haetsal" -> "heonilha:haetsal" in the world keys and the player's item ids
	void RenameNamespace(Json& doc)
	{
		Json worlds = Json::MakeObject();
		for (const auto& m : doc.Get("worlds").Members())
			worlds.Set(Renamed(m.first), m.second);
		doc.Set("worlds", std::move(worlds));
		const Json* player = doc.Find("player");
		if (!player || !player->IsObject())
			return;
		Json p = *player;
		Json items = Json::MakeArray();
		for (const Json& it : p.Get("items").Items())
		{
			Json copy = it;
			if (copy.IsObject())
				copy.Set("id", Renamed(copy.Get("id").Str()));
			items.Push(std::move(copy));
		}
		p.Set("items", std::move(items));
		doc.Set("player", std::move(p));
	}

	// Lifts a document one version at a time up to FORMAT_VERSION. A new format adds a step here;
	// files on disk are only rewritten by the next save.
	void Upgrade(Json& doc, int from)
	{
		for (int v = from; v < SaveData::FORMAT_VERSION; ++v)
		{
			switch (v)
			{
			case 2:   // 2 -> 3: this game's namespace was "core", now the author's own (worlds get merged)
				RenameNamespace(doc);
				break;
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

	// "heonilha:potion" -> "potion"; ids without a namespace are ours (a hand-edited save); "" for another namespace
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

bool SaveData::SelfTest()
{
	// a format-2 save as the previous release wrote it, in a scratch folder (the real save is not touched)
	const std::string keepDir = s_Dir;
	s_Dir = "logs/savecheck";
	SetPaths();
	_mkdir("logs");
	_mkdir(SAVE_DIR);
	DeleteFileA(BACKUP_PATH);
	{
		std::ofstream out(SAVE_PATH, std::ios::trunc | std::ios::binary);
		out << R"({"format": "haetsal-save", "version": 2,
			"player": {"level": 7, "gold": 230, "attr": [5, 8, 5, 6], "hp": 50, "karma": 3,
				"items": [{"id": "core:potion", "count": 3}, {"id": "kim:fish", "count": 2}], "kim_badge": 1},
			"worlds": {"core:haetsal": {"version": 1, "seed": 20261021}, "kim:lake": {"fish": 9}}})";
	}
	int failures = 0;
	auto expect = [&](bool ok, const char* what) {
		std::cout << "savecheck: " << (ok ? "ok   " : "FAIL ") << what << "\n";
		failures += !ok;
	};
	PlayerProgress p;
	expect(Load(p), "format 2 save loads");
	expect(p.level == 7 && p.gold == 230, "player fields kept");
	int potions = 0;
	for (const InventorySlot& s : p.inventory)
		if (s.item == "potion")
			potions += s.count;
	expect(potions == 3, "core:potion read as our potion");
	Json world;
	expect(LoadWorld("heonilha:haetsal", world) && world.Get("seed").Int() == 20261021, "core:haetsal found as heonilha:haetsal");
	expect(Save(p, "heonilha:haetsal", &world), "saves");
	Json doc;
	const std::string text = TextUtil::ReadUtf8File(SAVE_PATH, nullptr);
	expect(Json::Parse(text, doc) && doc.Get("version").Int() == FORMAT_VERSION, "written as the current format");
	expect(doc.Get("worlds").Find("heonilha:haetsal") && !doc.Get("worlds").Find("core:haetsal"), "old world key gone");
	expect(doc.Get("worlds").Find("kim:lake") != nullptr, "another student's world block kept");
	bool fish = false, corePotion = false, ourPotion = false;
	for (const Json& it : doc.Get("player").Get("items").Items())
	{
		fish |= it.Get("id").Str() == "kim:fish";
		corePotion |= it.Get("id").Str() == "core:potion";
		ourPotion |= it.Get("id").Str() == "heonilha:potion";
	}
	expect(fish && ourPotion && !corePotion, "items renamed, other namespaces kept");
	expect(doc.Get("player").Get("kim_badge").Int() == 1, "unknown player fields kept");
	s_Dir = keepDir;
	SetPaths();
	std::cout << "savecheck: " << (failures ? "FAILED" : "OK") << "\n";
	return failures == 0;
}
