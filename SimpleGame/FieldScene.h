#pragma once

#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "Scene.h"
#include "Ui.h"
#include "World.h"
#include "WorldView.h"

// Level 1 "뒷산 사냥터": a randomly generated, fully reachable field where the player hunts
// monsters for experience, picks up drops, levels up and spends stat points.
// Logic lives in FieldScene.cpp, HUD and windows in FieldHud.cpp.
class FieldScene : public Scene
{
public:
	FieldScene(GameContext& ctx, uint32_t seed);
	~FieldScene() override;

	void Update(float dt) override;
	void Render() override;
	void SetupDebug(int scene) override;
	const char* MonitorName() const override { return "field"; }
	void ReportZones(JsonWriter& w) const override;

private:
	enum class MState { Idle, Wander, Chase, Windup, Attack, Recover, Stunned, Return, Dying, Dead };
	enum class Overlay { None, Stats, Pause, Result };

	struct MonsterFrames
	{
		std::vector<const Sprite*> idle, move, attack, hurt;
	};

	struct Monster
	{
		const MonsterDef* def = nullptr;
		const MonsterFrames* frames = nullptr;
		float x = 0.f, y = 0.f, homeX = 0.f, homeY = 0.f;
		float hp = 1.f;
		MState state = MState::Idle;
		float stateT = 0.f;
		float animT = 0.f;
		float cooldown = 0.f;
		float targetX = 0.f, targetY = 0.f;
		float dirX = 1.f, dirY = 0.f;
		float z = 0.f;
		float vx = 0.f, vy = 0.f;          // knockback (tiles/s)
		float flash = 0.f;
		float hpShow = 0.f;
		float hpTrail = 1.f;
		float spawnFx = 0.f;               // 1 -> 0 while fading in
		float alertT = -1.f;
		float stuckT = 0.f;
		float hopT = 0.f;
		float respawnT = 0.f;
		bool faceLeft = true;
		bool moving = false;
		bool hitPlayer = false;
		bool airborne = false;
	};

	struct Player
	{
		float x = 0.f, y = 0.f;
		Facing facing = Facing::Down;
		bool moving = false;
		float animT = 0.f;
		float aimX = 0.f, aimY = 1.f;      // last screen-space direction (normalized)
		float attackT = -1.f;              // seconds into the swing, <0 when idle
		float attackDur = 0.38f;
		float dirX = 1.f, dirY = 0.f;      // world-space swing direction
		bool attackHit = false;
		bool queued = false;
		float invuln = 0.f;
		float flash = 0.f;
		float potionCd = 0.f;
		float calmT = 0.f;                 // time since last damage (regen)
		float deadT = -1.f;
		float hpTrail = 1.f;
	};

	struct Drop
	{
		std::string item;
		int count = 1;
		bool exp = false;                  // experience gem instead of an item
		float x = 0.f, y = 0.f, z = 0.f;
		float vx = 0.f, vy = 0.f, vz = 0.f;
		float t = 0.f;
		bool magnet = false;
	};

	struct FloatText
	{
		std::wstring text;
		float x = 0.f, y = 0.f, z = 0.f;
		float t = 0.f, life = 0.9f;
		Color color;
		int style = 0;                     // 0 damage, 1 crit, 2 small info
	};

	struct Effect
	{
		FxType type = FxType::Glow;
		float x = 0.f, y = 0.f, z = 0.f;
		float t = 0.f, life = 0.3f;
		float angle = 0.f, size = 1.f;
		Color color, color2;
		bool followPlayer = false;
		bool ground = true;
	};

	struct Spark
	{
		float x = 0.f, y = 0.f, z = 0.f;
		float vx = 0.f, vy = 0.f, vz = 0.f;
		float t = 0.f, life = 0.5f, size = 3.f;
		Color color;
		bool gravity = true;
	};

	struct Chest
	{
		int object = -1;
		float x = 0.f, y = 0.f;
		bool opened = false;
	};

	struct StatLayout
	{
		float x, y, w, h;
		float rowY[ATTR_COUNT];
		float minusX, plusX, btnY, btnSize;
		float resetX, applyX, actionY, actionW, actionH;
		float closeX, closeY, closeSize;
	};

	// ---- setup (FieldScene.cpp)
	void Generate(uint32_t seed);
	void SpawnMonster(Monster& m, bool fadeIn);
	const MonsterFrames* FramesFor(const std::string& sprite);
	float Rand01();

	// ---- simulation (FieldScene.cpp)
	void UpdateWorld(float dt);
	void UpdatePlayer(float dt);
	void StartAttack(float screenDx, float screenDy);
	void ResolveAttack();
	void UpdateMonster(Monster& m, float dt);
	void MoveMonster(Monster& m, float dx, float dy, bool* blocked);
	void DamageMonster(Monster& m, int amount, bool crit, float kx, float ky);
	void KillMonster(Monster& m);
	void DamagePlayer(float amount, float fromX, float fromY);
	void UpdateDrops(float dt);
	void Collect(const Drop& d);
	void SpawnDrops(const std::vector<DropEntry>& table, float x, float y, float bonus);
	void AddExp(int amount);
	void UsePotion();
	void TryInteract();
	void UpdateEffects(float dt);
	void UpdateObjectives();
	void Burst(float x, float y, float z, int count, const Color& color, float speed, float size);
	void AddText(const std::wstring& text, float x, float y, float z, const Color& color, int style);
	int NearestChest() const;
	bool NearGate() const;

	// ---- windows (FieldHud.cpp)
	void UpdateOverlay(float dt);
	StatLayout ComputeStatLayout() const;
	void ApplyStats();

	// ---- rendering (FieldScene.cpp / FieldHud.cpp)
	void DrawMonster(const Monster& m, float sx, float sy);
	void DrawPlayer(float sx, float sy);
	void DrawGroundEffects();
	void DrawTopEffects();
	void DrawWorldUi();
	void DrawHud();
	void DrawPlayerPanel();
	void DrawObjectives(float y);
	void DrawMinimap();
	void DrawQuickBar();
	void DrawBanner();
	void DrawStatWindow();
	void DrawPauseMenu();
	void DrawResult();
	void DrawDeath();
	void ToScreen(float wx, float wy, float& sx, float& sy) const;

	Renderer* m_R;
	PlayerProgress& m_P;
	World m_World;
	FieldLayout m_Layout;
	Camera m_Cam;
	std::mt19937 m_Rng;
	uint32_t m_Seed = 0;

	std::map<std::string, MonsterFrames> m_Frames;
	const Sprite* m_Shadow = nullptr;
	const Sprite* m_Gem = nullptr;
	const Sprite* m_ChestOpen = nullptr;
	CharacterSprites m_PlayerSprites;

	Player m_Player;
	std::vector<Monster> m_Monsters;
	std::vector<Drop> m_Drops;
	std::vector<FloatText> m_Texts;
	std::vector<Effect> m_Effects;
	std::vector<Spark> m_Sparks;
	std::vector<Chest> m_Chests;
	Ui::ToastList m_Toasts;

	float m_Time = 0.f;           // scene time (freezes during hit stop)
	float m_PlayTime = 0.f;
	float m_HitStop = 0.f;
	float m_Shake = 0.f;
	float m_HurtVignette = 0.f;
	float m_ExpPopup = 0.f;
	int m_ExpPopupValue = 0;
	float m_LevelBannerT = -1.f;
	float m_AreaTitleT = 0.f;
	int m_LastLevelShown = 1;

	Overlay m_Overlay = Overlay::None;
	float m_OverlayT = 0.f;
	int m_MenuRow = 0;
	int m_Pending[ATTR_COUNT] = {};
	float m_RowAnim = 0.f;

	int m_GoalLevel = 5;
	bool m_StatsApplied = false;
	bool m_Cleared = false;
	bool m_HintLevelUp = false;
	std::map<std::string, int> m_Kills;
	int m_GoldEarned = 0;
	int m_ItemsEarned = 0;
	int m_ChestsOpened = 0;
};
