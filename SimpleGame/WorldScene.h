#pragma once

#include "WorldGate.h"
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "DialogueView.h"
#include "Rumor.h"
#include "Scene.h"
#include "Ui.h"
#include "World.h"
#include "WorldData.h"
#include "WorldView.h"

// The open world: five villages joined by roads, monsters roaming the wilds between them.
// The player, bot adventurers and every villager are Actors that share movement and combat;
// villagers carry rumors (Rumor.h) from mouth to mouth and from village to village.
// Design: docs/world_design.md.
//   WorldScene.cpp  setup, update loop, combat, monsters, drops, effects, world rendering
//   WorldPk.cpp     PK rules (players and villagers), bot adventurers
//   WorldNpc.cpp    villagers: daily routine, chatter and gossip, fear, guards, carriers, talking, rumors
//   WorldHud.cpp    HUD, labels, minimap, windows
class WorldScene : public Scene
{
public:
	WorldScene(GameContext& ctx, bool newGame);
	~WorldScene() override;

	void Update(float dt) override;
	void Render() override;
	void SetupDebug(int scene) override;
	const char* MonitorName() const override { return "world"; }
	void ReportZones(JsonWriter& w) const override;
	uint64_t StateHash(std::vector<std::pair<std::string, uint64_t>>* parts) const override;   // WorldSave.cpp

	// World state that outlives a session: this world's block in save/save.json (SaveData.h) -
	// villagers (who they are, alive or not, what they remember), rumors and beliefs, quests,
	// visited villages, opened chests, where the player stood. See WorldSave.cpp.
	static const char* WORLD_SAVE_PATH;   // format 1 file, only read to migrate it
	std::string WorldKey() const;         // "heonilha:haetsal"
	Json SaveWorld() const;
	bool LoadWorld();

private:
	bool ApplyWorld(const Json& block);   // WorldSave.cpp: restores a world block
	// shared by WorldScene.cpp, WorldPk.cpp and WorldNpc.cpp
	static constexpr float TILE_PX = 45.25f;        // one world unit on the unsquashed ground plane (px)
	static constexpr float SCREEN_SPEED = 150.f;
	static constexpr float PLAYER_RADIUS = 0.3f;
	static constexpr float ATTACK_RANGE = 1.65f;
	static constexpr float ATTACK_COS = 0.2f;        // ~78 degrees to each side
	static constexpr int PK_MIN_LEVEL = 3;           // newcomers can neither attack nor be attacked by players
	static constexpr float TALK_RANGE = 1.8f;

	enum class MState { Idle, Wander, Chase, Windup, Attack, Recover, Stunned, Return, Dying, Dead };
	enum class Overlay { None, Stats, Pause, Result, Shop, Quests, Worlds };
	enum class ActorKind { Player, Bot, Npc };

	struct MonsterFrames
	{
		std::vector<const Sprite*> idle, move, attack, hurt;
	};

	struct Monster
	{
		const MonsterDef* def = nullptr;
		const MonsterFrames* frames = nullptr;
		int pool = -1;                     // respawn spot pool (OverworldLayout::spawnPools)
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
		int target = -1;                   // index into m_Actors being chased
	};

	enum class BotStyle { Peaceful, Pker, Guard };
	enum class BotMind { Hunt, Engage, Retreat, Wander };

	// Anyone with a body and a health bar: the local player (m_Actors[0]), bot adventurers and
	// villagers. They all run the same movement and combat code; only the controller differs.
	struct Actor
	{
		ActorKind kind = ActorKind::Bot;
		bool local = false;
		std::wstring name;
		PlayerProgress prog;               // stats and health of bots and villagers; the player uses m_P
		const CharacterSprites* sprites = nullptr;
		Color tint = Color(1.f, 1.f, 1.f, 1.f);
		int npc = -1;                      // index into m_Npcs for villagers
		bool pkMode = false;               // may attack innocent players and villagers
		float hostileT = 0.f;              // > 0: purple name after attacking an innocent
		int foe = -1;                      // actor this one is fighting (self-defense / chosen victim)
		float foeT = 0.f;
		int killer = -1;                   // actor that landed the last blow, -1 for monsters
		int lostGold = 0;                  // dropped on the last PK death (death screen)

		// bot brain
		BotStyle style = BotStyle::Peaceful;
		int seed = -1;                     // bot template (name, build) in WorldPk.cpp
		BotMind mind = BotMind::Wander;
		int monTarget = -1;
		int ignoreMon = -1;
		float ignoreT = 0.f;
		float thinkT = 0.f;
		float swingCd = 0.f;
		float stuckT = 0.f;
		float wanderX = 0.f, wanderY = 0.f;
		int potions = 0;
		bool inSafe = true;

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

	enum class NpcRole { Farmer, Fisher, Merchant, Woodcutter, Elder, Kid, Guard, Youth, Carrier, Special };
	enum class NpcTask { Idle, Walk, Chat, Talk, Flee, Defend, Travel, Sleep, Hunt };
	enum QuestStage { QUEST_NONE, QUEST_ACTIVE, QUEST_READY, QUEST_DONE };

	struct QuestState
	{
		int state = QUEST_NONE;
		int progress = 0;
	};

	// The villager side of an Actor: who they are, where they live, what they are doing.
	struct Npc
	{
		int actor = -1;
		int village = -1;                  // home village
		std::string id;                    // special NPC id ("elder"...) or "<village>.<n>"
		std::string look;                  // sprite set
		NpcRole role = NpcRole::Youth;
		bool special = false;              // authored dialogue / own art: never attackable
		bool female = false;
		Vec2 home;                         // doorstep
		Vec2 post;                         // special NPCs: where they stay
		Facing postFacing = Facing::Down;
		bool stationary = false;           // special NPCs that never leave their post
		bool indoors = false;              // asleep at home: not drawn, not talkable, not a witness
		float thinkT = 0.f;                // next decision tick (villager AI decides at 10 Hz, see UpdateNpc)
		float bedHour = 22.f, wakeHour = 6.f;

		NpcTask task = NpcTask::Idle;
		float taskT = 0.f;                 // idle: time left; walking: give-up timer
		float linger = 0.f;                // how long to stay once the walk is done
		std::vector<Vec2> path;
		int pathIdx = 0;
		Vec2 goal;
		float stuckT = 0.f;
		bool repathed = false;
		float repathCd = 0.f;
		int chatWith = -1;                 // npc index
		float chatCd = 0.f;
		float bubbleT = -1.f;              // speech bubble while chatting / reacting
		std::wstring bubble;
		bool bubbleRumor = false;          // the bubble is a rumor (shown in full when overheard)
		bool bubbleAboutPlayer = false;
		float fearT = 0.f;
		float fearX = 0.f, fearY = 0.f;
		// carriers
		int destVillage = -1;
		float stayT = 0.f;
		bool away = false;
		// life
		float respawnT = -1.f;
		int generation = 0;
		int lastAttacker = -1;
		float assaultCd = 0.f;
		int askedRumor = -1;               // last rumor about the player they asked the player about
		// hunting (WorldHunt.cpp): guards, young people and woodcutters go out for monsters and grow
		float huntT = 0.f;                 // time left on this outing
		float huntCd = 0.f;                // rest before the next outing
		float huntRumorCd = 0.f;
		int huntKills = 0;                 // monsters this villager has killed (this generation)
		bool surpassed = false;            // has already outgrown the player once (news told)
		// relationship with the player (special NPCs)
		int affinity = 0;
		bool greeted = false;
		std::string tone;
		std::vector<std::wstring> memories;
		int barkIndex = 0;
	};

	// An unwitnessed killing: found later by whoever walks past.
	struct Corpse
	{
		RumorFact fact;
		float x = 0.f, y = 0.f;
		float age = 0.f;
		bool found = false;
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
		int follow = -1;                   // actor index the effect stays on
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

	// ---- setup (WorldScene.cpp)
	void SpawnMonster(Monster& m, bool fadeIn);
	void RespawnMonster(Monster& m);
	void SpawnBots();
	const MonsterFrames* FramesFor(const std::string& sprite);
	const CharacterSprites* SpritesFor(const std::string& id);
	float Rand01();

	// ---- actors (WorldScene.cpp)
	Actor& Me() { return m_Actors[0]; }
	const Actor& Me() const { return m_Actors[0]; }
	PlayerProgress& Prog(Actor& a) { return a.local ? m_P : a.prog; }
	const PlayerProgress& Prog(const Actor& a) const { return a.local ? m_P : a.prog; }
	int Index(const Actor& a) const { return (int)(&a - m_Actors.data()); }
	static bool Alive(const Actor& a) { return a.deadT < 0.f; }
	bool IsNpc(const Actor& a) const { return a.kind == ActorKind::Npc; }
	bool IsSpecial(const Actor& a) const { return a.npc >= 0 && m_Npcs[a.npc].special; }
	bool Hidden(const Actor& a) const { return a.npc >= 0 && m_Npcs[a.npc].indoors; }
	Vec2 RespawnPoint(float x, float y) const;

	// ---- simulation (WorldScene.cpp)
	void UpdateWorld(float dt);
	void RebuildActorGrid();
	void RebuildMonsterGrid();
	void UpdateActor(Actor& a, float dt);
	void UpdateLocal(Actor& a, float dt);
	void MoveActor(Actor& a, float dwx, float dwy, bool* blocked);
	void StartAttack(Actor& a, float screenDx, float screenDy);
	bool AdvanceAttack(Actor& a, float dt);    // true when the swing ended this frame
	void ResolveAttack(Actor& a);
	void UpdateMonster(Monster& m, float dt);
	void MoveMonster(Monster& m, float dx, float dy, bool* blocked);
	void DamageMonster(Monster& m, int amount, bool crit, float kx, float ky, int attacker);
	void KillMonster(Monster& m, int killer);
	void DamageActor(Actor& t, float amount, float fromX, float fromY, int attacker, bool crit = false);
	void KillActor(Actor& t, int killer);

	// ---- PK rules (WorldPk.cpp)
	bool InSafeZone(float x, float y) const;
	bool Purple(const Actor& a) const { return a.hostileT > 0.f; }
	bool Red(const Actor& a) const { return Prog(a).karma < 0; }
	bool Flagged(const Actor& a) const { return Purple(a) || Red(a); }
	bool CanAttack(const Actor& a, const Actor& t) const;
	void OnPkHit(Actor& attacker, Actor& victim);
	void OnPkKill(Actor& killer, Actor& victim, bool victimWasFlagged);
	void DropOnDeath(Actor& victim);
	void TogglePkMode();
	Color NameColor(const Actor& a) const;

	// ---- bot adventurers (WorldPk.cpp)
	void UpdateBot(Actor& a, float dt);
	void BotSpendPoints(Actor& a);
	void BotPickTargets(Actor& a);
	int NearestMonsterFor(const Actor& a, float maxDist) const;

	// ---- villagers (WorldNpc.cpp)
	void SpawnVillagers();
	int AddNpc(int village, const std::string& look, NpcRole role, const std::wstring& name, const std::string& id, bool special);
	void SetupNpcStats(Actor& a, NpcRole role);
	std::wstring VillagerName(NpcRole role, bool female);
	void UpdateNpc(Actor& a, float dt);
	void NpcPickTask(Npc& n, Actor& a);
	bool LineWalkable(Vec2 a, Vec2 b) const;
	bool FindPath(Vec2 start, Vec2 goal, std::vector<Vec2>& outPath);
	bool NpcGo(Npc& n, const Actor& a, Vec2 goal, bool viaPlaza);
	bool NpcFollow(Npc& n, Actor& a, float dt, float speed);   // true when the path is done
	void NpcFace(Actor& a, float x, float y);
	void NpcSay(Npc& n, const std::wstring& text, float time, bool rumor, bool aboutPlayer);
	void NpcSocial(float dt);
	void NpcRespawn(Actor& a, Npc& n);
	void OnNpcHurt(Actor& victim, int attacker);
	void AlertGuards(int village, int attacker, float x, float y);
	int ReportFact(RumorFact fact, float x, float y, int victimActor, bool corpse, float range);
	void UpdateRumors(float dt);
	void UpdateVillageEvents(float dt);
	void RememberPlayerRumor(int rumorId);
	std::wstring RumorSummary(int rumorId) const;
	std::vector<int> SpreadableRumorsFor(int npc) const;
	int VillageAt(float x, float y) const;     // -1 out in the wilds
	int NearestVillage(float x, float y) const;
	std::wstring PlaceName(float x, float y) const;
	int NearestTalkable() const;
	void TalkTo(int actor);
	void OnDialogueShow(const DialogueNode& node);
	void OnDialogueChoose(const DialogueChoice& c);
	void UpdateVillageVisit(float dt);

	// ---- village hunters (WorldHunt.cpp)
	bool IsHunter(const Npc& n) const;
	bool WantsHunt(const Npc& n, const Actor& a) const;
	bool StartHunt(Npc& n, Actor& a, float budget, int target);
	void RecruitHunters(const Npc& leader, float budget, int target);
	void EndHunt(Npc& n, Actor& a, bool wounded);
	void UpdateHunt(Npc& n, Actor& a, float dt, bool think);
	bool HuntDefend(Npc& n, Actor& a);       // a hunter bitten by a monster fights back
	void OnNpcKill(int killer, const Monster& m);
	void NpcGainExp(Actor& a, int amount);
	void NpcSpendPoints(Actor& a);
	Color RoleColor(NpcRole role) const;
	std::wstring RoleLabel(NpcRole role) const;

	// ---- a living village: clock, sleep, lamps, named neighbours, favours (WorldLife.cpp)
	const char* RoleKey(NpcRole role) const;
	float Hour() const;
	int Phase() const;
	float Darkness() const;
	std::wstring ClockText() const;
	void UpdateClock(float dt);
	float AggroScale() const;
	bool ShouldSleep(const Npc& n) const;
	void AssignSleepHours(Npc& n);
	void DrawNight();
	Vec2 SpecialPost(int village, const std::string& post) const;
	int SpawnSpecials(int village);
	int NpcById(const std::string& id) const;
	std::wstring SpeakerName(const std::string& id) const;
	bool QuestAvailable(int q) const;
	std::wstring QuestProgressText(int q) const;
	void SetQuestState(int q, int state);
	void AcceptQuest(int q);
	void OnQuestKill(const MonsterDef& def, float x, float y);
	void UpdateQuests(float dt);
	void CompleteQuest(int q, int receiverNpc);
	bool QuestTalk(int npcIdx, const std::string& followNode);

	// ---- items, experience & feedback (WorldScene.cpp)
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
	bool NearBusStop() const;
	bool PreferBusStop(int npc) const;
	void BeforeQuit() override;

	// ---- windows (WorldHud.cpp)
	struct ShopRow
	{
		std::string item;
		int price = 0;
		int owned = 0;
	};
	void UpdateOverlay(float dt);
	StatLayout ComputeStatLayout() const;
	void ApplyStats();
	bool IsShopkeeper(const Npc& n) const;
	void OpenShop(int npcIdx);
	void CloseShop();
	float ShopBuyMult() const;
	float ShopSellMult() const;
	std::vector<ShopRow> BuildShopRows() const;
	void ExecuteShopAction(int row);
	void DrawShopWindow();

	// ---- rendering (WorldScene.cpp / WorldHud.cpp)
	void DrawMonster(const Monster& m, float sx, float sy);
	void DrawActor(const Actor& a, float sx, float sy);
	void DrawActorTags();
	void DrawNpcBubbles();
	void DrawPkStatus(float y);
	void DrawVillagePanel(float y);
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
	void DrawQuestLog();   // WorldHud.cpp: the favours in hand (L)
	void DrawWorldGate();  // WorldHud.cpp: the bus stop's list of worlds
	void DrawPauseMenu();
	void DrawResult();
	void DrawDeath();
	void ToScreen(float wx, float wy, float& sx, float& sy) const;

	Renderer* m_R;
	PlayerProgress& m_P;
	World& m_World;
	const OverworldLayout& m_Layout;
	const WorldDef& m_Def;
	Camera m_Cam;
	std::mt19937 m_Rng;

	std::map<std::string, MonsterFrames> m_Frames;
	std::map<std::string, CharacterSprites> m_CharSprites;
	const Sprite* m_Shadow = nullptr;
	const Sprite* m_Gem = nullptr;
	const Sprite* m_ChestOpen = nullptr;
	const Sprite* m_ChestClosed = nullptr;
	const CharacterSprites* m_PlayerSprites = nullptr;

	std::vector<Actor> m_Actors;       // [0] local player, then bots, then villagers
	std::vector<Npc> m_Npcs;
	std::vector<Monster> m_Monsters;
	std::vector<Drop> m_Drops;
	std::vector<FloatText> m_Texts;
	std::vector<Effect> m_Effects;
	std::vector<Spark> m_Sparks;
	std::vector<Chest> m_Chests;
	std::vector<WorldEntry> m_Worlds;   // Assets/data/worlds.txt, this world first
	int m_LaunchWorld = -1;             // chosen at the bus stop: started by BeforeQuit
	std::vector<Corpse> m_Corpses;
	Ui::ToastList m_Toasts;

	RumorSystem m_Rumors;
	std::vector<std::vector<unsigned char>> m_RumorArrived;   // [rumor root][village]: monitor "arrived" events
	DialogueView m_Dialogue;
	int m_TalkNpc = -1;
	int m_AskRumorId = -1;
	std::string m_AskFollowNode;
	std::vector<int> m_PlayerRumors;
	float m_SocialT = 0.f;
	float m_SuspectT = 0.f;
	float m_OverheardCd = 0.f;
	float m_EventT = 22.f;
	float m_Clock = 0.f;          // seconds into the current in-game day
	int m_Day = 1;
	std::vector<Vec2> m_Lamps;
	std::vector<QuestState> m_Quests;   // parallel to m_Def.quests
	float m_QuestT = 0.f;

	struct NavScratch
	{
		std::vector<uint32_t> seenGen;
		std::vector<uint32_t> closedGen;
		std::vector<float> gScore;
		std::vector<int> parent;
		uint32_t gen = 0;
	};
	NavScratch m_Nav;
	int m_GridN = 0;
	std::vector<std::vector<int>> m_ActorGrid;
	std::vector<std::vector<int>> m_MonsterGrid;

	int m_CurrentVillage = -1;
	std::vector<unsigned char> m_Visited;
	int m_BannerVillage = -1;
	float m_BannerT = -1.f;

	float m_Time = 0.f;           // scene time (freezes during hit stop)
	float m_PlayTime = 0.f;
	float m_HitStop = 0.f;
	float m_Shake = 0.f;
	float m_HurtVignette = 0.f;
	float m_ExpPopup = 0.f;
	int m_ExpPopupValue = 0;
	float m_LevelBannerT = -1.f;
	int m_LastLevelShown = 1;

	Overlay m_Overlay = Overlay::None;
	float m_OverlayT = 0.f;
	int m_MenuRow = 0;
	int m_Pending[ATTR_COUNT] = {};
	float m_RowAnim = 0.f;
	bool m_ShopSellMode = false;
	int m_ShopNpc = -1;
	int m_ShopVillage = -1;

	int m_GoalLevel = 5;
	bool m_StatsApplied = false;
	bool m_Cleared = false;
	bool m_HintLevelUp = false;
	std::map<std::string, int> m_Kills;
	int m_NpcKills = 0;
	float m_SurpassToastT = -100.f;    // scene time of the last "a villager outgrew you" toast
	int m_GoldEarned = 0;
	int m_ItemsEarned = 0;
	int m_ChestsOpened = 0;
};
