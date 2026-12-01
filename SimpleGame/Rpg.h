#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// Character progression
// ---------------------------------------------------------------------------
enum Attr { ATTR_STR, ATTR_DEX, ATTR_VIT, ATTR_LUK, ATTR_COUNT };

struct DerivedStats
{
	int maxHp = 0;
	int attack = 0;
	float defense = 0.f;
	float attackSpeed = 1.f;   // multiplier
	float moveSpeed = 1.f;     // multiplier
	float critChance = 0.f;    // 0..1
	float critDamage = 1.5f;   // multiplier
	float dropBonus = 0.f;     // added to drop chances as a multiplier (0.1 = +10%)
};

DerivedStats ComputeDerived(int level, const int attr[ATTR_COUNT]);
int ExpToNext(int level);
// Damage after defense; defense has diminishing returns so it never fully negates a hit.
float Mitigate(float damage, float defense);

struct InventorySlot
{
	std::string item;
	int count = 0;
};

struct PlayerProgress
{
	int level = 1;
	int exp = 0;
	int points = 0;
	int gold = 0;
	int attr[ATTR_COUNT] = { 5, 5, 5, 5 };
	float hp = 0.f;
	int karma = 0;                     // PK alignment: < 0 is a chaotic (red-named) player killer
	std::vector<InventorySlot> inventory;

	void Reset();
	DerivedStats Stats() const { return ComputeDerived(level, attr); }
	int AddExp(int amount);            // returns the number of levels gained
	void AddItem(const std::string& id, int count);
	int Count(const std::string& id) const;
	bool Consume(const std::string& id);
};

// ---------------------------------------------------------------------------
// Data definitions (Assets/data/rpg.txt)
// ---------------------------------------------------------------------------
struct DropEntry
{
	std::string item;
	float chance = 1.f;
	int minCount = 1;
	int maxCount = 1;
};

enum class MonsterKind { Slime, Walker, Charger };

struct MonsterDef
{
	std::string id;
	std::string sprite;
	std::wstring name;
	MonsterKind kind = MonsterKind::Slime;
	int level = 1;
	float hp = 20.f;
	float attack = 5.f;
	float defense = 0.f;
	int exp = 5;
	float speed = 1.5f;        // tiles/s while chasing
	float aggro = 5.f;         // tiles
	float range = 1.2f;        // distance at which it starts an attack
	float windup = 0.5f;       // telegraph duration (s)
	float attackTime = 0.35f;  // lunge / leap / charge duration (s)
	float dashSpeed = 5.f;     // tiles/s during the attack
	float cooldown = 1.2f;
	float radius = 0.35f;
	float scale = 1.f;
	float respawn = 14.f;
	bool elite = false;
	bool poise = false;        // attacks cannot be interrupted by hits
	float hpBarHeight = 64.f;  // pixels above the ground for the health bar
	std::vector<DropEntry> drops;
};

enum class ItemKind { Gold, Consumable, Material };

struct ItemDef
{
	std::string id;
	std::string icon;
	std::wstring name;
	std::wstring desc;
	ItemKind kind = ItemKind::Material;
	int value = 1;             // gold per coin / heal percent for potions
	int price = 0;             // base gold price for shop trading
};

struct FieldDef
{
	int goalLevel = 5;
	int size = 112;
	int chests = 4;
	std::vector<std::pair<std::string, int>> population;
	std::vector<DropEntry> chestDrops;
};

class RpgDatabase
{
public:
	bool Load(const std::string& path);

	const MonsterDef* Monster(const std::string& id) const;
	const ItemDef* Item(const std::string& id) const;
	const FieldDef& Field() const { return m_Field; }
	const std::vector<std::string>& MonsterOrder() const { return m_MonsterOrder; }

private:
	std::unordered_map<std::string, MonsterDef> m_Monsters;
	std::unordered_map<std::string, ItemDef> m_Items;
	std::vector<std::string> m_MonsterOrder;
	FieldDef m_Field;
};
