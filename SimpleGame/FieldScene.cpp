#include "stdafx.h"
#include "FieldScene.h"

#include <algorithm>
#include <cmath>

using namespace Ui;
using WorldView::FacingFromScreen;

namespace
{
	const float HW = WorldView::HW;
	const float HH = WorldView::HH;
	const float PI = 3.14159265f;

	const float VERTICAL_FACTOR = 0.62f;
	const float BASE_ATTACK_TIME = 0.42f;
	const float HIT_FRACTION = 0.32f;
	const float IFRAMES = 0.8f;
	const float PVP_IFRAMES = 0.35f;         // shorter so duels keep a rhythm
	const float PVP_DAMAGE = 0.6f;           // player-vs-player hits are scaled down
	const float PLAYER_RESPAWN = 2.8f;
	const float BOT_RESPAWN = 8.f;
	const float MAGNET_RADIUS = 2.4f;
	const float EXP_MAGNET_RADIUS = 4.2f;
	const float INTERACT_RANGE = 1.6f;
	const float LEASH = 15.f;
	const float DYING_TIME = 0.7f;

	const Color WORLD_TINT(1.0f, 0.98f, 0.93f, 1.f);
	const Color C_DAMAGE(1.f, 1.f, 1.f, 1.f);
	const Color C_CRIT = Color::Rgb(255, 208, 84);
	const Color C_HURT = Color::Rgb(255, 104, 96);
	const Color C_HEAL = Color::Rgb(128, 236, 128);
	const Color C_EXP = Color::Rgb(176, 244, 120);
	const Color C_GOLD_TEXT = Color::Rgb(255, 214, 110);

	float Len(float x, float y) { return std::sqrt(x * x + y * y); }

	const char* const FIELD_ZONE = "field.backhill";
}

// out-of-class definitions for the shared constants (needed when ODR-used before C++17)
constexpr float FieldScene::TILE_PX;
constexpr float FieldScene::SCREEN_SPEED;
constexpr float FieldScene::PLAYER_RADIUS;
constexpr float FieldScene::ATTACK_RANGE;
constexpr float FieldScene::ATTACK_COS;
constexpr float FieldScene::SAFE_RADIUS;
constexpr int FieldScene::PK_MIN_LEVEL;

// ---------------------------------------------------------------------------
// setup
// ---------------------------------------------------------------------------
FieldScene::FieldScene(GameContext& ctx, uint32_t seed)
	: Scene(ctx), m_R(ctx.r), m_P(ctx.player), m_Rng(seed ^ 0x5bd1e995u)
{
	m_Shadow = ctx.atlas.Get("shadow");
	m_Gem = ctx.atlas.Get("exp_gem");
	m_ChestOpen = ctx.atlas.Get("chest_open");
	m_PlayerSprites.Load(ctx.atlas, "player", true);
	m_GoalLevel = ctx.rpg.Field().goalLevel;
	if (m_P.hp <= 0.f)
		m_P.hp = (float)m_P.Stats().maxHp;
	m_LastLevelShown = m_P.level;

	Generate(seed);
	m_Toasts.Push(L"J 키 또는 마우스 왼쪽 버튼으로 공격합니다", GOLD, ctx.atlas.Find("icon_sword"));
	m_Toasts.Push(L"몬스터를 쓰러뜨려 Lv." + std::to_wstring(m_GoalLevel) + L"까지 성장하세요", Color::Rgb(176, 244, 120), m_Gem);
}

FieldScene::~FieldScene()
{
	m_World.Release(m_R);
}

float FieldScene::Rand01()
{
	return std::uniform_real_distribution<float>(0.f, 1.f)(m_Rng);
}

const FieldScene::MonsterFrames* FieldScene::FramesFor(const std::string& sprite)
{
	auto it = m_Frames.find(sprite);
	if (it != m_Frames.end())
		return &it->second;
	MonsterFrames& f = m_Frames[sprite];
	const Atlas& atlas = m_Ctx.atlas;
	auto load = [&](const char* pose, std::vector<const Sprite*>& out) {
		for (int i = 0;; ++i)
		{
			const Sprite* s = atlas.Find(sprite + "_" + pose + "_" + std::to_string(i));
			if (!s)
				break;
			out.push_back(s);
		}
	};
	load("idle", f.idle);
	load("move", f.move);
	load("attack", f.attack);
	load("hurt", f.hurt);
	if (f.move.empty()) f.move = f.idle;
	if (f.attack.empty()) f.attack = f.idle;
	if (f.hurt.empty()) f.hurt = f.idle;
	return &f;
}

void FieldScene::Generate(uint32_t seed)
{
	m_Seed = seed;
	const FieldDef& f = m_Ctx.rpg.Field();
	m_World.BuildField(m_R, m_Ctx.atlas, seed, f.size, f.population, f.chests, m_Layout);

	m_Actors.clear();
	Actor me;
	me.local = true;
	me.name = L"햇살마을 새내기";
	me.x = m_Layout.spawn.x + 0.5f;
	me.y = m_Layout.spawn.y + 1.0f;
	m_Actors.push_back(me);
	m_P.hp = std::max(m_P.hp, 1.f);
	SpawnBots();

	m_Monsters.clear();
	for (const MonsterSpawn& s : m_Layout.monsters)
	{
		const MonsterDef* def = m_Ctx.rpg.Monster(s.monster);
		if (!def)
			continue;
		Monster m;
		m.def = def;
		m.frames = FramesFor(def->sprite);
		m.homeX = s.x;
		m.homeY = s.y;
		SpawnMonster(m, false);
		m.stateT = Rand01() * 2.f;
		m_Monsters.push_back(m);
	}
	m_Chests.clear();
	for (size_t i = 0; i < m_Layout.chests.size(); ++i)
		m_Chests.push_back({ m_Layout.chestObjects[i], m_Layout.chests[i].x, m_Layout.chests[i].y, false });
	m_Drops.clear();
	m_Texts.clear();
	m_Effects.clear();
	m_Sparks.clear();
	m_ChestsOpened = 0;
	m_AreaTitleT = 0.f;
	WorldView::Follow(m_Cam, Me().x, Me().y, 0.f, true);
}

void FieldScene::SpawnMonster(Monster& m, bool fadeIn)
{
	const MonsterDef* def = m.def;
	const MonsterFrames* frames = m.frames;
	const float hx = m.homeX, hy = m.homeY;
	m = Monster();
	m.def = def;
	m.frames = frames;
	m.homeX = m.x = hx;
	m.homeY = m.y = hy;
	m.hp = def->hp;
	m.spawnFx = fadeIn ? 1.f : 0.f;
	m.faceLeft = Rand01() < 0.5f;
}

// ---------------------------------------------------------------------------
// update
// ---------------------------------------------------------------------------
void FieldScene::Update(float dt)
{
	m_OverlayT += dt;
	m_Toasts.Update(dt);
	if (m_LevelBannerT >= 0.f)
		m_LevelBannerT += dt;
	m_AreaTitleT += dt;

	if (m_Overlay != Overlay::None)
	{
		UpdateOverlay(dt);
		return;
	}

	Input& in = m_Ctx.input;
	if (in.Pressed(Input::Cancel))
	{
		m_Overlay = Overlay::Pause;
		m_OverlayT = 0.f;
		m_MenuRow = 0;
		return;
	}
	if (in.Pressed(Input::Stats) && Alive(Me()))
	{
		m_Overlay = Overlay::Stats;
		m_OverlayT = 0.f;
		m_MenuRow = 0;
		return;
	}

	float wdt = dt;
	if (m_HitStop > 0.f)
	{
		m_HitStop -= dt;
		wdt = dt * 0.05f;
	}
	m_Time += wdt;
	m_PlayTime += dt;
	UpdateWorld(wdt);

	WorldView::Follow(m_Cam, Me().x, Me().y, dt, false);
	m_Cam.shakeX = (Rand01() - 0.5f) * 2.f * m_Shake;
	m_Cam.shakeY = (Rand01() - 0.5f) * 2.f * m_Shake;
	m_Shake = std::max(0.f, m_Shake - dt * 36.f);
	m_HurtVignette = std::max(0.f, m_HurtVignette - dt * 1.6f);
	m_ExpPopup = std::max(0.f, m_ExpPopup - dt);
	if (m_ExpPopup <= 0.f)
		m_ExpPopupValue = 0;
	UpdateObjectives();
}

void FieldScene::UpdateWorld(float dt)
{
	for (Actor& a : m_Actors)
		UpdateActor(a, dt);
	for (Monster& m : m_Monsters)
		UpdateMonster(m, dt);

	// soft separation so packs do not stack on one spot
	for (size_t i = 0; i < m_Monsters.size(); ++i)
	{
		Monster& a = m_Monsters[i];
		if (a.state == MState::Dying || a.state == MState::Dead)
			continue;
		for (size_t j = i + 1; j < m_Monsters.size(); ++j)
		{
			Monster& b = m_Monsters[j];
			if (b.state == MState::Dying || b.state == MState::Dead)
				continue;
			const float dx = b.x - a.x, dy = b.y - a.y;
			const float d = Len(dx, dy);
			const float minD = a.def->radius + b.def->radius;
			if (d < minD && d > 1e-4f)
			{
				const float push = (minD - d) * 0.5f;
				const float nx = dx / d * push, ny = dy / d * push;
				if (!m_World.Blocked(a.x - nx, a.y - ny, a.def->radius))
				{
					a.x -= nx;
					a.y -= ny;
				}
				if (!m_World.Blocked(b.x + nx, b.y + ny, b.def->radius))
				{
					b.x += nx;
					b.y += ny;
				}
			}
		}
	}
	UpdateDrops(dt);
	UpdateEffects(dt);
}

// timers, regeneration, death and respawn shared by the local player and bots
void FieldScene::UpdateActor(Actor& a, float dt)
{
	PlayerProgress& pr = Prog(a);
	const DerivedStats st = pr.Stats();

	a.invuln = std::max(0.f, a.invuln - dt);
	a.flash = std::max(0.f, a.flash - dt * 5.f);
	a.potionCd = std::max(0.f, a.potionCd - dt);
	a.hostileT = std::max(0.f, a.hostileT - dt);
	a.foeT = std::max(0.f, a.foeT - dt);
	a.calmT += dt;
	const float frac = pr.hp / std::max(1, st.maxHp);
	a.hpTrail = a.hpTrail > frac ? std::max(frac, a.hpTrail - dt * 0.6f) : frac;

	if (!Alive(a))
	{
		a.deadT += dt;
		a.moving = false;
		if (a.deadT > (a.local ? PLAYER_RESPAWN : BOT_RESPAWN))
		{
			a.deadT = -1.f;
			a.x = m_Layout.spawn.x + 0.5f + (a.local ? 0.f : (Rand01() - 0.5f) * 2.f);
			a.y = m_Layout.spawn.y + 1.0f + (a.local ? 0.f : Rand01() * 1.5f);
			pr.hp = (float)st.maxHp;
			a.invuln = 2.f;
			a.hpTrail = 1.f;
			a.foe = -1;
			a.killer = -1;
			a.mind = BotMind::Wander;
			a.monTarget = -1;
			if (a.local)
			{
				WorldView::Follow(m_Cam, a.x, a.y, 0.f, true);
				m_Toasts.Push(L"캠프에서 정신을 차렸습니다. 무리하지 마세요!", Color::Rgb(130, 190, 255));
			}
			else
				a.potions = std::max(a.potions, 2);
		}
		return;
	}

	if (a.calmT > 5.f && pr.hp < st.maxHp)
		pr.hp = std::min((float)st.maxHp, pr.hp + st.maxHp * 0.025f * dt);

	const bool safe = InSafeZone(a.x, a.y);
	if (a.local && safe != a.inSafe)
	{
		if (safe)
			m_Toasts.Push(L"캠프 안전 지대 · 플레이어끼리 공격할 수 없습니다", Color::Rgb(130, 200, 255));
		else
			m_Toasts.Push(L"PK 가능 지역에 들어섰습니다", Color::Rgb(255, 120, 110), m_Ctx.atlas.Find("icon_sword"));
	}
	a.inSafe = safe;

	if (a.local)
		UpdateLocal(a, dt);
	else
		UpdateBot(a, dt);
}

void FieldScene::MoveActor(Actor& a, float dwx, float dwy, bool* blocked)
{
	auto hit = [&](float x, float y) { return m_World.Blocked(x, y, PLAYER_RADIUS); };
	bool moved = true;
	if (!hit(a.x + dwx, a.y + dwy))
	{
		a.x += dwx;
		a.y += dwy;
	}
	else if (!hit(a.x + dwx, a.y))
		a.x += dwx;
	else if (!hit(a.x, a.y + dwy))
		a.y += dwy;
	else
		moved = false;
	if (blocked)
		*blocked = !moved;
}

bool FieldScene::AdvanceAttack(Actor& a, float dt)
{
	if (a.attackT < 0.f)
		return false;
	a.attackT += dt;
	if (!a.attackHit && a.attackT >= a.attackDur * HIT_FRACTION)
		ResolveAttack(a);
	if (a.attackT < a.attackDur)
		return false;
	a.attackT = -1.f;
	return true;
}

void FieldScene::UpdateLocal(Actor& p, float dt)
{
	Input& in = m_Ctx.input;
	const DerivedStats st = m_P.Stats();
	if (in.Pressed(Input::PkMode))
		TogglePkMode();

	float sx = 0.f, sy = 0.f;
	if (in.Held(Input::Left)) sx -= 1.f;
	if (in.Held(Input::Right)) sx += 1.f;
	if (in.Held(Input::Up)) sy -= 1.f;
	if (in.Held(Input::Down)) sy += 1.f;
	p.moving = sx != 0.f || sy != 0.f;
	const bool attacking = p.attackT >= 0.f;
	if (p.moving)
	{
		const float len = Len(sx, sy);
		p.aimX = sx / len;
		p.aimY = sy / len;
		const float speed = SCREEN_SPEED * st.moveSpeed * (attacking ? 0.35f : 1.f);
		const float vx = p.aimX * speed;
		const float vy = p.aimY * speed * VERTICAL_FACTOR;
		float dwx, dwy;
		WorldView::ScreenDeltaToWorld(vx * dt, vy * dt, dwx, dwy);
		MoveActor(p, dwx, dwy, nullptr);
		if (!attacking)
			p.facing = sx != 0.f ? (sx < 0.f ? Facing::Left : Facing::Right) : (sy < 0.f ? Facing::Up : Facing::Down);
		p.animT += dt;
	}
	else
		p.animT = 0.f;

	// attacking: hold J or the left mouse button to keep swinging (mouse aims at the cursor)
	const bool mouseAttack = in.Held(Input::MouseLeft) && in.MouseInside();
	const bool keyAttack = in.Held(Input::Attack);
	auto aimDelta = [&](float& dx, float& dy) {
		if (mouseAttack)
		{
			float psx, psy;
			ToScreen(p.x, p.y, psx, psy);
			dx = in.MouseX() - psx;
			dy = (in.MouseY() - (psy - 34.f)) ;
		}
		else
		{
			dx = p.aimX;
			dy = p.aimY;
		}
	};
	if (p.attackT < 0.f && (mouseAttack || keyAttack))
	{
		float dx, dy;
		aimDelta(dx, dy);
		StartAttack(p, dx, dy);
	}
	else if (p.attackT >= 0.f)
	{
		if (in.Pressed(Input::Attack) || (in.Pressed(Input::MouseLeft) && in.MouseInside()))
			p.queued = true;
		if (AdvanceAttack(p, dt) && p.queued)
		{
			p.queued = false;
			float dx, dy;
			aimDelta(dx, dy);
			StartAttack(p, dx, dy);
		}
	}

	if (in.Pressed(Input::Potion))
		UsePotion();
	if (in.Pressed(Input::Confirm))
		TryInteract();
}

void FieldScene::StartAttack(Actor& p, float dx, float dy)
{
	float len = Len(dx, dy);
	if (len < 1e-3f)
	{
		dx = p.aimX;
		dy = p.aimY;
		len = Len(dx, dy);
	}
	dx /= len;
	dy /= len;
	p.aimX = dx;
	p.aimY = dy;
	float wx, wy;
	WorldView::ScreenDeltaToWorld(dx, dy, wx, wy);
	const float wl = Len(wx, wy);
	p.dirX = wx / wl;
	p.dirY = wy / wl;
	p.facing = FacingFromScreen(dx, dy);
	p.attackDur = BASE_ATTACK_TIME / Prog(p).Stats().attackSpeed;
	p.attackT = 0.f;
	p.attackHit = false;

	Effect e;
	e.type = FxType::Slash;
	e.follow = Index(p);
	e.ground = false;
	e.life = p.attackDur * 0.8f;
	e.angle = std::atan2(p.dirX + p.dirY, p.dirX - p.dirY);
	e.size = ATTACK_RANGE * TILE_PX * 1.08f;
	e.color = Color(1.f, 1.f, 1.f, 0.95f);
	e.color2 = p.pkMode ? Color::Rgb(255, 130, 120) : Color::Rgb(170, 214, 255);
	e.z = 26.f;
	m_Effects.push_back(e);
}

void FieldScene::ResolveAttack(Actor& p)
{
	p.attackHit = true;
	const DerivedStats st = Prog(p).Stats();
	const int self = Index(p);
	bool any = false, anyCrit = false;
	bool involvesMe = p.local;
	for (Monster& m : m_Monsters)
	{
		if (m.state == MState::Dying || m.state == MState::Dead || m.spawnFx > 0.4f)
			continue;
		const float ox = m.x - p.x, oy = m.y - p.y;
		const float d = Len(ox, oy);
		if (d > ATTACK_RANGE + m.def->radius)
			continue;
		if (d > 0.55f && (ox * p.dirX + oy * p.dirY) / d < ATTACK_COS)
			continue;
		float base = st.attack * (0.9f + 0.2f * Rand01());
		const bool crit = Rand01() < st.critChance;
		if (crit)
			base *= st.critDamage;
		const int dmg = std::max(1, (int)std::lround(Mitigate(base, m.def->defense)));
		const float kx = d > 0.01f ? ox / d : p.dirX, ky = d > 0.01f ? oy / d : p.dirY;
		DamageMonster(m, dmg, crit, kx, ky, self);
		any = true;
		anyCrit = anyCrit || crit;
	}

	// other players: the local player hits anyone the PK rules allow inside the arc,
	// bots only ever hit the one player they chose to fight
	for (Actor& t : m_Actors)
	{
		if (&t == &p || !CanAttack(p, t))
			continue;
		if (!p.local && Index(t) != p.foe)
			continue;
		const float ox = t.x - p.x, oy = t.y - p.y;
		const float d = Len(ox, oy);
		if (d > ATTACK_RANGE + PLAYER_RADIUS)
			continue;
		if (d > 0.55f && (ox * p.dirX + oy * p.dirY) / d < ATTACK_COS)
			continue;
		float base = st.attack * PVP_DAMAGE;
		const bool crit = Rand01() < st.critChance;
		if (crit)
			base *= st.critDamage;
		DamageActor(t, base, p.x, p.y, self, crit);
		any = true;
		anyCrit = anyCrit || crit;
		involvesMe = involvesMe || t.local;
	}
	if (any && involvesMe)
	{
		m_HitStop = anyCrit ? 0.09f : 0.05f;
		m_Shake = std::max(m_Shake, anyCrit ? 7.f : 4.f);
	}
}

void FieldScene::DamageMonster(Monster& m, int amount, bool crit, float kx, float ky, int attacker)
{
	const MonsterDef& def = *m.def;
	m.hp -= (float)amount;
	if (attacker >= 0)
		m.target = attacker;   // turn on whoever hit it
	m.flash = 1.f;
	m.hpShow = 4.f;
	const float kb = def.poise ? 0.8f : 4.8f;
	m.vx = kx * kb;
	m.vy = ky * kb;
	if (!def.poise || (m.state != MState::Windup && m.state != MState::Attack))
	{
		if (m.state != MState::Stunned || m.stateT < 0.2f)
		{
			m.state = MState::Stunned;
			m.stateT = def.poise ? 0.12f : 0.3f;
			m.z = 0.f;
			m.airborne = false;
		}
	}
	if (m.alertT < 0.f)
		m.alertT = 0.f;

	AddText(std::to_wstring(amount), m.x, m.y, def.hpBarHeight * 0.6f, crit ? C_CRIT : C_DAMAGE, crit ? 1 : 0);
	Burst(m.x, m.y, def.hpBarHeight * 0.4f, crit ? 14 : 8, crit ? C_CRIT : Color(1.f, 0.96f, 0.85f), crit ? 4.f : 3.f, crit ? 3.6f : 2.8f);
	Effect flash;
	flash.type = FxType::Glow;
	flash.ground = false;
	flash.x = m.x;
	flash.y = m.y;
	flash.z = def.hpBarHeight * 0.4f;
	flash.life = 0.16f;
	flash.size = crit ? 70.f : 46.f;
	flash.color = crit ? Color(1.f, 0.85f, 0.4f, 0.9f) : Color(1.f, 1.f, 1.f, 0.75f);
	flash.color2 = flash.color;
	m_Effects.push_back(flash);

	if (m.hp <= 0.f)
		KillMonster(m, attacker);
}

void FieldScene::KillMonster(Monster& m, int killer)
{
	const MonsterDef& def = *m.def;
	m.state = MState::Dying;
	m.stateT = 0.f;
	m.hp = 0.f;
	m.z = 0.f;
	m.target = -1;

	if (killer >= 0)
	{
		// hunting slowly washes a player killer's name clean
		PlayerProgress& kp = Prog(m_Actors[killer]);
		if (kp.karma < 0)
			kp.karma = std::min(0, kp.karma + 5);
	}
	if (killer > 0)
	{
		// a bot's kill: it takes the experience itself, loot stays on the ground for anyone
		Actor& bot = m_Actors[killer];
		if (bot.prog.AddExp(def.exp) > 0)
			BotSpendPoints(bot);
		SpawnDrops(def.drops, m.x, m.y, 0.f);
		Burst(m.x, m.y, 20.f, 12, Color::Rgb(255, 190, 110), 4.f, 3.f);
		return;
	}
	++m_Kills[def.id];

	JsonWriter e = m_Ctx.monitor.BeginEvent("monster.killed");
	e.Field("zone", FIELD_ZONE).Field("monster", def.id).Field("monster_name", def.name)
		.Field("elite", def.elite).Field("player_level", m_P.level);
	m_Ctx.monitor.Send(e);

	// experience gems burst out and fly to the player
	int total = def.exp;
	const int pieces = std::max(2, std::min(8, total / 4));
	for (int i = 0; i < pieces; ++i)
	{
		Drop d;
		d.exp = true;
		d.count = total / (pieces - i);
		total -= d.count;
		d.x = m.x;
		d.y = m.y;
		const float ang = Rand01() * 2.f * PI, sp = 1.2f + Rand01() * 1.6f;
		d.vx = std::cos(ang) * sp;
		d.vy = std::sin(ang) * sp;
		d.z = 20.f;
		d.vz = 180.f + Rand01() * 120.f;
		m_Drops.push_back(d);
	}
	SpawnDrops(def.drops, m.x, m.y, m_P.Stats().dropBonus);
	Burst(m.x, m.y, 20.f, def.elite ? 40 : 16, def.elite ? C_CRIT : Color::Rgb(255, 190, 110), def.elite ? 6.f : 4.f, 3.2f);
	Effect ring;
	ring.type = FxType::Ring;
	ring.x = m.x;
	ring.y = m.y;
	ring.life = 0.45f;
	ring.size = (def.elite ? 3.2f : 1.5f) * TILE_PX;
	ring.color = Color(1.f, 0.85f, 0.55f, 0.8f);
	ring.color2 = Color(1.f, 0.6f, 0.3f, 1.f);
	m_Effects.push_back(ring);
	if (def.elite)
	{
		m_Shake = std::max(m_Shake, 12.f);
		m_HitStop = 0.18f;
		m_Toasts.Push(def.name + L"을(를) 쓰러뜨렸습니다!", C_CRIT);
	}
}

// attacker: actor index for player-vs-player hits, -1 for monsters
void FieldScene::DamageActor(Actor& p, float amount, float fromX, float fromY, int attacker, bool crit)
{
	if (p.invuln > 0.f || !Alive(p))
		return;
	PlayerProgress& pr = Prog(p);
	const DerivedStats st = pr.Stats();
	const bool pvp = attacker >= 0;
	if (pvp)
		OnPkHit(m_Actors[attacker], p);
	const int dmg = std::max(1, (int)std::lround(Mitigate(amount * (0.9f + 0.2f * Rand01()), st.defense)));
	pr.hp -= (float)dmg;
	p.invuln = pvp ? PVP_IFRAMES : IFRAMES;
	p.flash = 1.f;
	p.calmT = 0.f;
	if (p.local)
	{
		m_Shake = std::max(m_Shake, 8.f);
		m_HurtVignette = 1.f;
	}
	const bool mine = p.local || (pvp && m_Actors[attacker].local);
	AddText(std::to_wstring(dmg), p.x, p.y, 70.f, p.local ? C_HURT : (crit ? C_CRIT : C_DAMAGE), crit && mine ? 1 : 0);
	Burst(p.x, p.y, 40.f, 8, C_HURT, 3.f, 2.6f);

	// knock the player back a little
	float kx = p.x - fromX, ky = p.y - fromY;
	const float kl = Len(kx, ky);
	if (kl > 1e-3f)
	{
		kx /= kl;
		ky /= kl;
		for (int i = 0; i < 6; ++i)
		{
			const float nx = p.x + kx * 0.08f, ny = p.y + ky * 0.08f;
			if (m_World.Blocked(nx, ny, PLAYER_RADIUS))
				break;
			p.x = nx;
			p.y = ny;
		}
	}

	if (pr.hp <= 0.f)
		KillActor(p, attacker);
}

void FieldScene::KillActor(Actor& p, int killer)
{
	PlayerProgress& pr = Prog(p);
	const bool wasFlagged = Flagged(p);
	pr.hp = 0.f;
	p.deadT = 0.f;
	p.attackT = -1.f;
	p.queued = false;
	p.killer = killer;
	p.lostGold = 0;
	const int self = Index(p);
	for (Monster& m : m_Monsters)
	{
		if (m.target != self)
			continue;
		m.target = -1;
		if (m.state != MState::Dying && m.state != MState::Dead)
			m.state = MState::Return;
	}
	if (killer >= 0)
		OnPkKill(m_Actors[killer], p, wasFlagged);

	if (p.local)
	{
		JsonWriter e = m_Ctx.monitor.BeginEvent("player.died");
		e.Field("zone", FIELD_ZONE).Field("level", m_P.level).Field("pk", killer >= 0);
		m_Ctx.monitor.Send(e);
		m_Toasts.Push(killer >= 0 ? m_Actors[killer].name + L"에게 쓰러졌습니다…" : std::wstring(L"쓰러졌습니다…"), C_HURT);
	}
}

// ---------------------------------------------------------------------------
// monster AI
// ---------------------------------------------------------------------------
void FieldScene::MoveMonster(Monster& m, float dx, float dy, bool* blocked)
{
	const float r = m.def->radius;
	auto ok = [&](float x, float y) {
		if (m_World.Blocked(x, y, r))
			return false;
		// never push into a player; the attack contact check happens before this distance
		const float minD = r + PLAYER_RADIUS;
		for (const Actor& a : m_Actors)
		{
			if (!Alive(a))
				continue;
			const float pdx = x - a.x, pdy = y - a.y;
			const float nd = pdx * pdx + pdy * pdy;
			if (nd < minD * minD && nd <= (m.x - a.x) * (m.x - a.x) + (m.y - a.y) * (m.y - a.y))
				return false;
		}
		return true;
	};
	bool moved = true;
	if (ok(m.x + dx, m.y + dy))
	{
		m.x += dx;
		m.y += dy;
	}
	else if (ok(m.x + dx, m.y))
		m.x += dx;
	else if (ok(m.x, m.y + dy))
		m.y += dy;
	else
		moved = false;
	if (blocked)
		*blocked = !moved;
	if (std::fabs(dx) + std::fabs(dy) > 1e-5f)
	{
		float sdx, sdy;
		WorldView::WorldDeltaToScreen(dx, dy, sdx, sdy);
		if (std::fabs(sdx) > 0.01f)
			m.faceLeft = sdx < 0.f;
	}
}

void FieldScene::UpdateMonster(Monster& m, float dt)
{
	const MonsterDef& def = *m.def;
	m.animT += dt;
	m.flash = std::max(0.f, m.flash - dt * 6.f);
	m.cooldown -= dt;
	m.hpShow -= dt;
	m.spawnFx = std::max(0.f, m.spawnFx - dt * 1.6f);
	if (m.alertT >= 0.f)
	{
		m.alertT += dt;
		if (m.alertT > 1.f)
			m.alertT = -2.f;   // shown once per engagement
	}
	const float frac = m.hp / def.hp;
	m.hpTrail = m.hpTrail > frac ? std::max(frac, m.hpTrail - dt * 0.8f) : frac;

	if (m.state == MState::Dead)
	{
		m.respawnT -= dt;
		const float pdx = m.homeX - Me().x, pdy = m.homeY - Me().y;
		if (m.respawnT <= 0.f && pdx * pdx + pdy * pdy > 10.f * 10.f)
			SpawnMonster(m, true);
		return;
	}
	if (m.state == MState::Dying)
	{
		m.stateT += dt;
		if (m.stateT >= DYING_TIME)
		{
			m.state = MState::Dead;
			m.respawnT = def.respawn * (0.85f + Rand01() * 0.3f);
		}
		return;
	}

	// knockback
	if (std::fabs(m.vx) + std::fabs(m.vy) > 0.01f)
	{
		MoveMonster(m, m.vx * dt, m.vy * dt, nullptr);
		const float k = std::exp(-dt * 10.f);
		m.vx *= k;
		m.vy *= k;
	}

	// target: keep the current one while it lives, otherwise notice the nearest player in range
	if (m.target >= 0 && !Alive(m_Actors[m.target]))
		m.target = -1;
	if (m.target < 0 && (m.state == MState::Idle || m.state == MState::Wander))
	{
		float best = def.aggro;
		for (const Actor& a : m_Actors)
		{
			const float d = Len(a.x - m.x, a.y - m.y);
			if (Alive(a) && d < best)
			{
				best = d;
				m.target = Index(a);
			}
		}
	}
	const bool playerAlive = m.target >= 0;
	const Actor& p = m_Actors[playerAlive ? m.target : 0];
	const float pdx = p.x - m.x, pdy = p.y - m.y;
	const float dist = playerAlive ? Len(pdx, pdy) : 1e9f;
	const float homeDist = Len(m.homeX - m.x, m.homeY - m.y);
	m.moving = false;

	auto moveToward = [&](float tx, float ty, float speed, bool* blocked) {
		const float dx = tx - m.x, dy = ty - m.y;
		const float d = Len(dx, dy);
		if (d < 1e-3f)
			return;
		if (def.kind == MonsterKind::Slime)
		{
			// slimes travel in hops: move only while airborne
			const float cycle = 0.8f, air = 0.44f;
			m.hopT += dt;
			const float ph = std::fmod(m.hopT, cycle);
			m.airborne = ph < air;
			m.z = m.airborne ? std::sin(PI * ph / air) * 14.f * def.scale : 0.f;
			if (!m.airborne)
				return;
			speed *= cycle / air;
		}
		const float step = std::min(d, speed * dt);
		MoveMonster(m, dx / d * step, dy / d * step, blocked);
		m.moving = true;
	};
	auto landed = [&]() {
		m.airborne = false;
		m.z = 0.f;
		m.hopT = 0.f;
	};
	auto aggro = [&]() { return playerAlive && dist < def.aggro; };

	switch (m.state)
	{
	case MState::Idle:
		landed();
		m.stateT -= dt;
		if (aggro())
		{
			m.state = MState::Chase;
			if (m.alertT < -1.f || m.alertT < 0.f)
				m.alertT = 0.f;
		}
		else if (m.stateT <= 0.f)
		{
			for (int attempt = 0; attempt < 6; ++attempt)
			{
				const float ang = Rand01() * 2.f * PI, r = 1.f + Rand01() * 3.f;
				const float tx = m.homeX + std::cos(ang) * r, ty = m.homeY + std::sin(ang) * r;
				if (m_World.TileOpen((int)tx, (int)ty))
				{
					m.targetX = tx;
					m.targetY = ty;
					m.state = MState::Wander;
					m.stateT = 4.f;
					break;
				}
			}
			if (m.state == MState::Idle)
				m.stateT = 1.f;
		}
		break;

	case MState::Wander:
	{
		m.stateT -= dt;
		bool blocked = false;
		moveToward(m.targetX, m.targetY, def.speed * 0.45f, &blocked);
		if (aggro())
		{
			m.state = MState::Chase;
			m.alertT = 0.f;
		}
		else if (m.stateT <= 0.f || blocked || Len(m.targetX - m.x, m.targetY - m.y) < 0.15f)
		{
			m.state = MState::Idle;
			m.stateT = 1.2f + Rand01() * 2.5f;
		}
		break;
	}

	case MState::Chase:
	{
		if (!playerAlive || dist > def.aggro * 2.2f || homeDist > LEASH)
		{
			m.target = -1;
			m.state = MState::Return;
			break;
		}
		const bool canStrike = m.cooldown <= 0.f && dist <= def.range + def.radius && !m.airborne;
		if (canStrike)
		{
			m.state = MState::Windup;
			m.stateT = def.windup;
			m.dirX = pdx / std::max(dist, 1e-3f);
			m.dirY = pdy / std::max(dist, 1e-3f);
			const float reach = std::min(dist, def.dashSpeed * def.attackTime);
			m.targetX = m.x + m.dirX * reach;
			m.targetY = m.y + m.dirY * reach;
			landed();
			float sdx, sdy;
			WorldView::WorldDeltaToScreen(pdx, pdy, sdx, sdy);
			m.faceLeft = sdx < 0.f;
			break;
		}
		if (dist > def.radius + PLAYER_RADIUS + 0.25f)
		{
			bool blocked = false;
			moveToward(p.x, p.y, def.speed, &blocked);
			m.stuckT = blocked ? m.stuckT + dt : 0.f;
			if (m.stuckT > 1.2f)
			{
				// give up on this approach and try again from a nearby spot
				m.stuckT = 0.f;
				m.state = MState::Idle;
				m.stateT = 0.f;
			}
		}
		else
		{
			landed();
			float sdx, sdy;
			WorldView::WorldDeltaToScreen(pdx, pdy, sdx, sdy);
			m.faceLeft = sdx < 0.f;
		}
		break;
	}

	case MState::Windup:
		m.stateT -= dt;
		if (def.kind == MonsterKind::Walker && m.stateT > def.windup * 0.4f && dist > 1e-3f)
		{
			// mushrooms keep turning toward the player until just before the lunge
			m.dirX = pdx / dist;
			m.dirY = pdy / dist;
		}
		if (m.stateT <= 0.f)
		{
			m.state = MState::Attack;
			m.stateT = def.attackTime;
			m.hitPlayer = false;
		}
		break;

	case MState::Attack:
	{
		const float progress = 1.f - m.stateT / def.attackTime;
		m.stateT -= dt;
		bool blocked = false;
		MoveMonster(m, m.dirX * def.dashSpeed * dt, m.dirY * def.dashSpeed * dt, &blocked);
		if (def.kind == MonsterKind::Slime)
			m.z = std::sin(PI * Ui::Clamp01(progress)) * 30.f * def.scale;
		const bool canHit = def.kind != MonsterKind::Slime || progress > 0.45f;
		if (!m.hitPlayer && canHit && playerAlive && dist < def.radius + PLAYER_RADIUS + 0.35f)
		{
			m.hitPlayer = true;
			DamageActor(m_Actors[m.target], def.attack, m.x, m.y, -1);
		}
		if (blocked && def.kind == MonsterKind::Charger)
		{
			m.state = MState::Stunned;
			m.stateT = 1.3f;
			m.cooldown = def.cooldown;
			m_Shake = std::max(m_Shake, dist < 8.f ? 5.f : 0.f);
			Burst(m.x + m.dirX * 0.4f, m.y + m.dirY * 0.4f, 20.f, 10, Color::Rgb(200, 180, 150), 3.f, 3.f);
			AddText(L"쿵!", m.x, m.y, 90.f, Color::Rgb(255, 240, 200), 2);
		}
		else if (m.stateT <= 0.f)
		{
			landed();
			if (def.kind == MonsterKind::Slime)
				Burst(m.x, m.y, 4.f, 6, Color::Rgb(160, 230, 140), 2.f, 2.4f);
			m.state = MState::Recover;
			m.stateT = def.kind == MonsterKind::Charger ? 0.8f : 0.45f;
			m.cooldown = def.cooldown;
		}
		break;
	}

	case MState::Recover:
		m.stateT -= dt;
		if (m.stateT <= 0.f)
			m.state = MState::Chase;
		break;

	case MState::Stunned:
		m.stateT -= dt;
		if (m.stateT <= 0.f)
			m.state = playerAlive ? MState::Chase : MState::Return;
		break;

	case MState::Return:
		m.hp = std::min(def.hp, m.hp + def.hp * 0.3f * dt);
		moveToward(m.homeX, m.homeY, def.speed * 1.2f, nullptr);
		if (homeDist < 0.4f || (m.stateT += dt) > 12.f)
		{
			m.state = MState::Idle;
			m.stateT = 1.f;
		}
		break;

	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// drops, experience, items
// ---------------------------------------------------------------------------
void FieldScene::SpawnDrops(const std::vector<DropEntry>& table, float x, float y, float bonus)
{
	for (const DropEntry& e : table)
	{
		if (Rand01() > e.chance * (1.f + bonus))
			continue;
		int count = e.minCount + (int)(Rand01() * (e.maxCount - e.minCount + 1));
		count = std::max(e.minCount, std::min(e.maxCount, count));
		const int pieces = std::min(count, 6);
		for (int i = 0; i < pieces; ++i)
		{
			Drop d;
			d.item = e.item;
			d.count = count / (pieces - i);
			count -= d.count;
			d.x = x;
			d.y = y;
			const float ang = Rand01() * 2.f * PI, sp = 0.8f + Rand01() * 1.6f;
			d.vx = std::cos(ang) * sp;
			d.vy = std::sin(ang) * sp;
			d.z = 16.f;
			d.vz = 200.f + Rand01() * 120.f;
			m_Drops.push_back(d);
		}
	}
}

void FieldScene::UpdateDrops(float dt)
{
	const Actor& p = Me();
	for (size_t i = 0; i < m_Drops.size();)
	{
		Drop& d = m_Drops[i];
		d.t += dt;
		const float dx = p.x - d.x, dy = p.y - d.y;
		const float dist = Len(dx, dy);
		if (!d.magnet)
		{
			if (d.z > 0.f || d.vz > 0.f)
			{
				d.vz -= 900.f * dt;
				d.z += d.vz * dt;
				if (d.z < 0.f)
				{
					d.z = 0.f;
					d.vz = std::fabs(d.vz) * 0.35f;
					if (d.vz < 60.f)
						d.vz = 0.f;
				}
			}
			const float nx = d.x + d.vx * dt, ny = d.y + d.vy * dt;
			if (!m_World.Blocked(nx, ny, 0.1f))
			{
				d.x = nx;
				d.y = ny;
			}
			else
				d.vx = d.vy = 0.f;
			const float drag = std::exp(-dt * (d.z > 0.f ? 1.5f : 9.f));
			d.vx *= drag;
			d.vy *= drag;
			const float radius = d.exp ? EXP_MAGNET_RADIUS : MAGNET_RADIUS;
			if (d.t > 0.55f && p.deadT < 0.f && dist < radius)
			{
				d.magnet = true;
				d.t = 0.f;
			}
		}
		else
		{
			const float speed = std::min(16.f, 5.f + d.t * 26.f);
			const float step = std::min(dist, speed * dt);
			if (dist > 1e-3f)
			{
				d.x += dx / dist * step;
				d.y += dy / dist * step;
			}
			d.z += (30.f - d.z) * std::min(1.f, dt * 8.f);
			if (dist < 0.3f)
			{
				Collect(d);
				m_Drops.erase(m_Drops.begin() + i);
				continue;
			}
		}
		++i;
	}
}

void FieldScene::Collect(const Drop& d)
{
	if (d.exp)
	{
		m_ExpPopupValue += d.count;
		m_ExpPopup = 1.3f;
		AddExp(d.count);
		Burst(Me().x, Me().y, 36.f, 3, C_EXP, 1.5f, 2.2f);
		return;
	}
	const ItemDef* item = m_Ctx.rpg.Item(d.item);
	if (!item)
		return;
	if (item->kind == ItemKind::Gold)
	{
		const int gold = item->value * d.count;
		m_P.gold += gold;
		m_GoldEarned += gold;
		AddText(L"+" + std::to_wstring(gold) + L" G", Me().x, Me().y, 96.f, C_GOLD_TEXT, 2);
	}
	else
	{
		m_P.AddItem(d.item, d.count);
		m_ItemsEarned += d.count;
		m_Toasts.Push(item->name + L" ×" + std::to_wstring(d.count) + L" 획득", Color::Rgb(150, 200, 255), m_Ctx.atlas.Find(item->icon));
	}
}

void FieldScene::AddExp(int amount)
{
	const int levels = m_P.AddExp(amount);
	if (levels <= 0)
		return;
	JsonWriter e = m_Ctx.monitor.BeginEvent("player.level_up");
	e.Field("zone", FIELD_ZONE).Field("level", m_P.level);
	m_Ctx.monitor.Send(e);
	Me().hpTrail = 1.f;
	m_LevelBannerT = 0.f;
	Effect pillar;
	pillar.type = FxType::Pillar;
	pillar.follow = 0;
	pillar.ground = false;
	pillar.life = 1.4f;
	pillar.color = Color(1.f, 0.9f, 0.5f, 1.f);
	pillar.color2 = Color(1.f, 1.f, 0.9f, 1.f);
	m_Effects.push_back(pillar);
	Effect ring;
	ring.type = FxType::Ring;
	ring.follow = 0;
	ring.life = 0.9f;
	ring.size = 3.4f * TILE_PX;
	ring.color = Color(1.f, 0.88f, 0.45f, 1.f);
	ring.color2 = Color(1.f, 0.98f, 0.8f, 1.f);
	m_Effects.push_back(ring);
	Burst(Me().x, Me().y, 30.f, 36, C_CRIT, 5.f, 3.4f);
	m_Toasts.Push(L"레벨 업!  Lv." + std::to_wstring(m_P.level) + L"  ·  스탯 포인트 +" + std::to_wstring(levels * 3), C_CRIT);
	if (!m_HintLevelUp)
	{
		m_HintLevelUp = true;
		m_Toasts.Push(L"C 키로 캐릭터 창을 열어 스탯 포인트를 분배하세요", GOLD);
	}
}

void FieldScene::UsePotion()
{
	Actor& p = Me();
	if (p.potionCd > 0.f || p.deadT >= 0.f)
		return;
	const DerivedStats st = m_P.Stats();
	if (m_P.Count("potion") <= 0)
	{
		AddText(L"물약이 없습니다", p.x, p.y, 100.f, Color(0.85f, 0.85f, 0.9f), 2);
		p.potionCd = 0.6f;
		return;
	}
	if (m_P.hp >= st.maxHp)
	{
		AddText(L"체력이 가득합니다", p.x, p.y, 100.f, Color(0.85f, 0.85f, 0.9f), 2);
		p.potionCd = 0.6f;
		return;
	}
	const ItemDef* item = m_Ctx.rpg.Item("potion");
	m_P.Consume("potion");
	const float heal = st.maxHp * (item ? item->value : 40) / 100.f;
	m_P.hp = std::min((float)st.maxHp, m_P.hp + heal);
	p.potionCd = 1.f;
	AddText(L"+" + std::to_wstring((int)heal), p.x, p.y, 80.f, C_HEAL, 0);
	Effect ring;
	ring.type = FxType::Ring;
	ring.follow = 0;
	ring.life = 0.6f;
	ring.size = 1.6f * TILE_PX;
	ring.color = Color(0.5f, 1.f, 0.55f, 0.9f);
	ring.color2 = Color(0.8f, 1.f, 0.8f, 1.f);
	m_Effects.push_back(ring);
	Burst(p.x, p.y, 30.f, 14, C_HEAL, 2.5f, 2.6f);
}

int FieldScene::NearestChest() const
{
	int best = -1;
	float bestD = INTERACT_RANGE;
	for (size_t i = 0; i < m_Chests.size(); ++i)
	{
		if (m_Chests[i].opened)
			continue;
		const float d = Len(m_Chests[i].x - Me().x, m_Chests[i].y - Me().y);
		if (d < bestD)
		{
			bestD = d;
			best = (int)i;
		}
	}
	return best;
}

bool FieldScene::NearGate() const
{
	return Len(m_Layout.gate.x - Me().x, m_Layout.gate.y - Me().y) < 1.8f;
}

void FieldScene::TryInteract()
{
	if (Me().deadT >= 0.f)
		return;
	const int c = NearestChest();
	if (c >= 0)
	{
		Chest& chest = m_Chests[c];
		chest.opened = true;
		m_World.SetObjectSprite(chest.object, m_ChestOpen);
		SpawnDrops(m_Ctx.rpg.Field().chestDrops, chest.x, chest.y, m_P.Stats().dropBonus);
		++m_ChestsOpened;
		JsonWriter e = m_Ctx.monitor.BeginEvent("chest.opened");
		e.Field("zone", FIELD_ZONE).Field("opened", m_ChestsOpened).Field("total", (int)m_Chests.size());
		m_Ctx.monitor.Send(e);
		Burst(chest.x, chest.y, 30.f, 26, C_CRIT, 4.f, 3.f);
		Effect glow;
		glow.type = FxType::Glow;
		glow.ground = false;
		glow.x = chest.x;
		glow.y = chest.y;
		glow.z = 20.f;
		glow.life = 0.6f;
		glow.size = 110.f;
		glow.color = Color(1.f, 0.85f, 0.4f, 0.9f);
		glow.color2 = glow.color;
		m_Effects.push_back(glow);
		m_Toasts.Push(L"보물상자를 열었습니다!  (" + std::to_wstring(m_ChestsOpened) + L"/" +
			std::to_wstring(m_Chests.size()) + L")", C_CRIT, m_Ctx.atlas.Find("chest_closed"));
		return;
	}
	if (NearGate())
		m_Request = SceneId::Village;
}

// ---------------------------------------------------------------------------
// effects & feedback
// ---------------------------------------------------------------------------
void FieldScene::Burst(float x, float y, float z, int count, const Color& color, float speed, float size)
{
	for (int i = 0; i < count; ++i)
	{
		Spark s;
		s.x = x;
		s.y = y;
		s.z = z;
		const float ang = Rand01() * 2.f * PI, sp = speed * (0.4f + Rand01() * 0.8f);
		s.vx = std::cos(ang) * sp;
		s.vy = std::sin(ang) * sp;
		s.vz = 120.f + Rand01() * 200.f;
		s.life = 0.35f + Rand01() * 0.4f;
		s.size = size * (0.6f + Rand01() * 0.7f);
		s.color = color;
		m_Sparks.push_back(s);
	}
}

void FieldScene::AddText(const std::wstring& text, float x, float y, float z, const Color& color, int style)
{
	FloatText t;
	t.text = text;
	t.x = x + (Rand01() - 0.5f) * 0.3f;
	t.y = y + (Rand01() - 0.5f) * 0.3f;
	t.z = z;
	t.color = color;
	t.style = style;
	t.life = style == 1 ? 1.1f : 0.9f;
	m_Texts.push_back(t);
}

void FieldScene::UpdateEffects(float dt)
{
	for (Effect& e : m_Effects)
	{
		e.t += dt;
		if (e.follow >= 0 && e.follow < (int)m_Actors.size())
		{
			e.x = m_Actors[e.follow].x;
			e.y = m_Actors[e.follow].y;
		}
	}
	m_Effects.erase(std::remove_if(m_Effects.begin(), m_Effects.end(), [](const Effect& e) { return e.t >= e.life; }), m_Effects.end());

	for (Spark& s : m_Sparks)
	{
		s.t += dt;
		if (s.gravity)
		{
			s.vz -= 700.f * dt;
			s.z += s.vz * dt;
			if (s.z < 0.f)
			{
				s.z = 0.f;
				s.vz *= -0.3f;
			}
		}
		s.x += s.vx * dt;
		s.y += s.vy * dt;
		const float drag = std::exp(-dt * 3.f);
		s.vx *= drag;
		s.vy *= drag;
	}
	m_Sparks.erase(std::remove_if(m_Sparks.begin(), m_Sparks.end(), [](const Spark& s) { return s.t >= s.life; }), m_Sparks.end());

	for (FloatText& t : m_Texts)
		t.t += dt;
	m_Texts.erase(std::remove_if(m_Texts.begin(), m_Texts.end(), [](const FloatText& t) { return t.t >= t.life; }), m_Texts.end());
}

void FieldScene::UpdateObjectives()
{
	const bool goalLevel = m_P.level >= m_GoalLevel;
	const bool goalStats = goalLevel && m_P.points == 0 && m_StatsApplied;
	if (goalLevel && goalStats && !m_Cleared)
	{
		m_Cleared = true;
		m_Overlay = Overlay::Result;
		m_OverlayT = 0.f;
		m_MenuRow = 0;
	}
}

// ---------------------------------------------------------------------------
// rendering
// ---------------------------------------------------------------------------
void FieldScene::ToScreen(float wx, float wy, float& sx, float& sy) const
{
	WorldView::ToScreen(m_R, m_Cam, wx, wy, sx, sy);
}

void FieldScene::Render()
{
	Renderer* r = m_R;
	r->BeginFrame(Color(0.1f, 0.14f, 0.1f));
	WorldView::DrawGround(m_Ctx, m_World, m_Cam, m_Ctx.forest, 0.28f);

	std::vector<WorldView::Actor> actors;
	actors.reserve(m_Actors.size() + m_Monsters.size() + m_Drops.size() + 4);

	for (size_t i = 0; i < m_Actors.size(); ++i)
	{
		const Actor& ac = m_Actors[i];
		if (!ac.local && ac.deadT > 1.3f)
			continue;   // dissolved; waiting to respawn at the camp
		WorldView::Actor pa;
		pa.wx = ac.x;
		pa.wy = ac.y;
		pa.seeThroughSource = ac.local || std::hypot(ac.x - Me().x, ac.y - Me().y) < 10.f;
		pa.shadow = [this, i](float sx, float sy) {
			if (Alive(m_Actors[i]))
				m_Ctx.atlas.Draw(m_R, m_Shadow, sx, sy, Color(1.f, 1.f, 1.f, 0.9f), false, 0.85f);
		};
		pa.draw = [this, i](float sx, float sy) { DrawActor(m_Actors[i], sx, sy); };
		actors.push_back(std::move(pa));
	}

	for (size_t i = 0; i < m_Monsters.size(); ++i)
	{
		const Monster& m = m_Monsters[i];
		if (m.state == MState::Dead)
			continue;
		WorldView::Actor a;
		a.wx = m.x;
		a.wy = m.y;
		const float shadowScale = (0.5f + m.def->radius * 1.5f) * std::max(0.55f, 1.f - m.z / 90.f);
		a.shadow = [this, shadowScale, i](float sx, float sy) {
			const Monster& mm = m_Monsters[i];
			const float alpha = mm.state == MState::Dying ? 1.f - mm.stateT / DYING_TIME : 1.f - mm.spawnFx;
			m_Ctx.atlas.Draw(m_R, m_Shadow, sx, sy, Color(1.f, 1.f, 1.f, 0.85f * alpha), false, shadowScale);
		};
		a.draw = [this, i](float sx, float sy) { DrawMonster(m_Monsters[i], sx, sy); };
		// keep monsters that matter in view readable when they walk behind trees
		const float near = std::hypot(m.x - Me().x, m.y - Me().y);
		if (m.def->elite || (near < 9.f && m.state != MState::Idle && m.state != MState::Wander))
		{
			a.seeThroughSource = true;
			a.seeHalfWidth = 28.f * m.def->scale;
			a.seeHeight = m.def->hpBarHeight * m.def->scale;
		}
		actors.push_back(std::move(a));
	}

	for (size_t i = 0; i < m_Drops.size(); ++i)
	{
		WorldView::Actor a;
		a.wx = m_Drops[i].x;
		a.wy = m_Drops[i].y;
		a.depthBias = 0.01f;
		a.shadow = [this, i](float sx, float sy) {
			const float s = 0.32f * std::max(0.4f, 1.f - m_Drops[i].z / 80.f);
			m_Ctx.atlas.Draw(m_R, m_Shadow, sx, sy, Color(1.f, 1.f, 1.f, 0.7f), false, s);
		};
		a.draw = [this, i](float sx, float sy) {
			const Drop& d = m_Drops[i];
			const float bob = d.magnet || d.z > 0.f ? 0.f : std::sin(m_Time * 4.f + d.x * 3.f) * 3.f + 3.f;
			const float y = sy - d.z - bob;
			if (d.exp)
			{
				FxParams glow;
				glow.type = FxType::Glow;
				glow.cx = sx;
				glow.cy = y - 12.f;
				glow.rx = glow.ry = 20.f;
				glow.color = Color(0.6f, 1.f, 0.5f, 0.7f);
				glow.color2 = glow.color;
				m_R->DrawFx(glow);
				m_Ctx.atlas.Draw(m_R, m_Gem, sx, y - 12.f, Color(1.f, 1.f, 1.f, 1.f), false, 0.8f);
			}
			else if (const ItemDef* item = m_Ctx.rpg.Item(d.item))
			{
				const Sprite* icon = m_Ctx.atlas.Find(item->icon);
				m_Ctx.atlas.Draw(m_R, icon, sx, y, Color(1.f, 1.f, 1.f, 1.f), false, 0.62f);
				const float tw = std::fmod(m_Time * 0.9f + d.x * 1.7f + d.y, 2.2f);
				if (tw < 0.5f)
				{
					FxParams sp;
					sp.type = FxType::Sparkle;
					sp.cx = sx + 8.f;
					sp.cy = y - 22.f;
					sp.rx = sp.ry = 12.f;
					sp.p0 = tw * 2.f;
					sp.color = Color(1.f, 1.f, 0.85f, std::sin(tw / 0.5f * PI));
					m_R->DrawFx(sp);
				}
			}
		};
		actors.push_back(std::move(a));
	}

	WorldView::Actor fire;
	fire.wx = m_Layout.campfire.x;
	fire.wy = m_Layout.campfire.y;
	fire.depthBias = 0.02f;
	fire.draw = [this](float sx, float sy) { WorldView::DrawCampfireFlame(m_Ctx, sx, sy); };
	actors.push_back(fire);

	WorldView::DrawWorld(m_Ctx, m_World, m_Cam, actors, WORLD_TINT, [this]() { DrawGroundEffects(); });
	DrawTopEffects();
	DrawWorldUi();
	DrawHud();
	r->Flush();
}

void FieldScene::DrawActor(const Actor& p, float sx, float sy)
{
	const Sprite* s = p.attackT >= 0.f ? m_PlayerSprites.Attack(p.facing, p.attackT / p.attackDur)
		: m_PlayerSprites.Pick(p.facing, p.moving, p.animT, m_Time + Index(p) * 0.37f);

	SpriteFx fx;
	fx.flash = p.flash * 0.8f;
	fx.flashRed = 1.f;
	Color tint(WORLD_TINT.r * p.tint.r, WORLD_TINT.g * p.tint.g, WORLD_TINT.b * p.tint.b, 1.f);
	if (p.deadT >= 0.f)
		fx.dissolve = Ui::Clamp01(p.deadT / 1.2f);
	else if (p.invuln > 0.f && p.flash <= 0.f && std::fmod(p.invuln, 0.16f) < 0.08f)
		tint.a = 0.55f;
	m_Ctx.atlas.Draw(m_R, s, sx, sy, tint, p.facing == Facing::Right, 1.f, &fx);
}

void FieldScene::DrawMonster(const Monster& m, float sx, float sy)
{
	const MonsterFrames& f = *m.frames;
	const Sprite* s = nullptr;
	switch (m.state)
	{
	case MState::Dying:
	case MState::Stunned:
		s = f.hurt[0];
		break;
	case MState::Windup:
		s = f.attack[0];
		break;
	case MState::Attack:
		s = f.attack.back();
		break;
	default:
		if (m.flash > 0.5f)
			s = f.hurt[0];
		else if (m.moving)
		{
			// frame rate scales with the frame count so the cycle length stays the same
			const float cycle = m.def->kind == MonsterKind::Charger ? 0.4f : 0.5f;
			s = f.move[((int)(m.animT / cycle * f.move.size())) % f.move.size()];
		}
		else
			s = f.idle[((int)(m.animT / 1.2f * f.idle.size())) % f.idle.size()];
		break;
	}
	SpriteFx fx;
	fx.flash = m.flash * 0.85f;
	fx.dissolve = m.state == MState::Dying ? Ui::Clamp01(m.stateT / DYING_TIME) : m.spawnFx;
	if (m.def->elite)
		fx.outline = 0.75f + 0.25f * std::sin(m_Time * 4.f);
	if (m.state == MState::Windup)
	{
		// pulse red while telegraphing
		fx.flashRed = 1.f;
		fx.flash = std::max(fx.flash, 0.35f * (0.5f + 0.5f * std::sin(m_Time * 30.f)));
	}
	float wobble = 0.f;
	if (m.state == MState::Windup && m.def->kind == MonsterKind::Charger)
		wobble = std::sin(m_Time * 60.f) * 1.5f;
	m_Ctx.atlas.Draw(m_R, s, sx + wobble, sy - m.z, WORLD_TINT, !m.faceLeft, m.def->scale, &fx);
}

void FieldScene::DrawGroundEffects()
{
	for (const Monster& m : m_Monsters)
	{
		if (m.state != MState::Windup)
			continue;
		const MonsterDef& def = *m.def;
		const float progress = 1.f - m.stateT / def.windup;
		float sx, sy;
		ToScreen(m.x, m.y, sx, sy);
		FxParams fx;
		fx.color = Color(1.f, 0.24f, 0.18f, 0.85f);
		fx.additive = 0.4f;
		if (def.kind == MonsterKind::Slime)
		{
			float tx, ty;
			ToScreen(m.targetX, m.targetY, tx, ty);
			fx.type = FxType::TelegraphCircle;
			fx.cx = tx;
			fx.cy = ty;
			fx.rx = (def.radius + 0.9f) * TILE_PX;
			fx.ry = fx.rx * 0.5f;
			fx.p0 = progress;
		}
		else
		{
			const float length = def.dashSpeed * def.attackTime + def.radius;
			fx.type = FxType::TelegraphLine;
			fx.cx = sx;
			fx.cy = sy;
			fx.rx = length * TILE_PX;
			fx.ry = fx.rx * 0.5f;
			fx.p0 = std::atan2(m.dirX + m.dirY, m.dirX - m.dirY);
			fx.p1 = (def.radius + 0.3f) * TILE_PX / fx.rx;
			fx.p2 = progress;
		}
		m_R->DrawFx(fx);
	}
	// edge of the camp safe zone, faint unless the player is near the line
	{
		const float cx = m_Layout.spawn.x + 0.5f, cy = m_Layout.spawn.y + 0.5f;
		const float edge = std::fabs(Len(Me().x - cx, Me().y - cy) - SAFE_RADIUS);
		if (edge < 8.f)
		{
			float sx, sy;
			ToScreen(cx, cy, sx, sy);
			FxParams fx;
			fx.type = FxType::Ring;
			fx.cx = sx;
			fx.cy = sy;
			fx.rx = SAFE_RADIUS * TILE_PX;
			fx.ry = fx.rx * 0.5f;
			fx.p0 = 0.98f;
			fx.p1 = 0.025f;
			const float a = 0.18f + 0.3f * Ui::Clamp01(1.f - edge / 4.f);
			fx.color = Color(0.55f, 0.8f, 1.f, a);
			fx.color2 = Color(0.8f, 0.92f, 1.f, a);
			m_R->DrawFx(fx);
		}
	}

	for (const Effect& e : m_Effects)
	{
		if (!e.ground)
			continue;
		float sx, sy;
		ToScreen(e.x, e.y, sx, sy);
		const float t = e.t / e.life;
		if (e.type == FxType::Ring)
		{
			FxParams fx;
			fx.type = FxType::Ring;
			fx.cx = sx;
			fx.cy = sy;
			fx.rx = e.size;
			fx.ry = e.size * 0.5f;
			fx.p0 = Ui::EaseOut(t) * 0.92f;
			fx.p1 = 0.14f;
			fx.color = Ui::Fade(e.color, 1.f - t);
			fx.color2 = e.color2;
			m_R->DrawFx(fx);
		}
	}
}

void FieldScene::DrawTopEffects()
{
	for (const Effect& e : m_Effects)
	{
		if (e.ground)
			continue;
		float sx, sy;
		ToScreen(e.x, e.y, sx, sy);
		const float t = e.t / e.life;
		FxParams fx;
		fx.color = e.color;
		fx.color2 = e.color2;
		switch (e.type)
		{
		case FxType::Slash:
			fx.type = FxType::Slash;
			fx.cx = sx;
			fx.cy = sy - e.z;
			fx.rx = e.size;
			fx.ry = e.size * 0.5f;
			fx.p0 = e.angle;
			fx.p1 = t;
			fx.p2 = 1.3f;
			break;
		case FxType::Pillar:
			fx.type = FxType::Pillar;
			fx.cx = sx;
			fx.cy = sy - 150.f;
			fx.rx = 52.f;
			fx.ry = 170.f;
			fx.p0 = t;
			break;
		case FxType::Glow:
			fx.type = FxType::Glow;
			fx.cx = sx;
			fx.cy = sy - e.z;
			fx.rx = e.size * (0.6f + 0.4f * t);
			fx.ry = fx.rx * 0.8f;
			fx.color = Ui::Fade(e.color, 1.f - t);
			break;
		default:
			continue;
		}
		m_R->DrawFx(fx);
	}
	for (const Spark& s : m_Sparks)
	{
		float sx, sy;
		ToScreen(s.x, s.y, sx, sy);
		const float a = 1.f - s.t / s.life;
		const float size = s.size * (0.5f + 0.5f * a);
		m_R->DrawSprite(m_Ctx.dot, sx - size, sy - s.z - size, size * 2.f, size * 2.f, 0, 0, 1, 1, Ui::Fade(s.color, a));
	}
}

// ---------------------------------------------------------------------------
// debug scenes for --shot captures
// ---------------------------------------------------------------------------
void FieldScene::SetupDebug(int scene)
{
	m_AreaTitleT = scene == 1 ? 1.0f : 10.f;
	m_Toasts = Ui::ToastList();
	Actor& p = Me();
	auto nearest = [&](const char* id) -> Monster* {
		Monster* best = nullptr;
		float bestD = 1e9f;
		for (Monster& m : m_Monsters)
		{
			if (m.def->id != id)
				continue;
			const float d = Len(m.x - p.x, m.y - p.y);
			if (d < bestD)
			{
				bestD = d;
				best = &m;
			}
		}
		return best;
	};
	auto placeNear = [&](Monster& m, float dx, float dy) {
		for (float s = 1.f; s > 0.2f; s -= 0.1f)
		{
			const float x = p.x + dx * s, y = p.y + dy * s;
			if (!m_World.Blocked(x, y, m.def->radius))
			{
				m.x = m.homeX = x;
				m.y = m.homeY = y;
				return;
			}
		}
	};

	switch (scene)
	{
	case 1: // combat at the camp edge
	{
		m_P.level = 2;
		m_P.exp = 30;
		p.x += 2.f;
		const char* ids[] = { "slime", "slime", "mushroom" };
		const float offs[3][2] = { { 1.1f, 0.5f }, { 1.6f, -0.9f }, { -0.4f, 1.9f } };
		for (int i = 0; i < 3; ++i)
		{
			if (Monster* m = nearest(ids[i]))
			{
				placeNear(*m, offs[i][0], offs[i][1]);
				m->state = MState::Chase;
			}
		}
		StartAttack(p, 1.f, 0.35f);
		for (Monster& m : m_Monsters)
			if (Len(m.x - p.x, m.y - p.y) < 2.2f && m.def->id == "slime")
			{
				DamageMonster(m, 9, true, 0.8f, 0.2f, 0);
				break;
			}
		m_HitStop = 0.f;
		m_P.hp = m_P.Stats().maxHp * 0.72f;
		SpawnDrops({ { "coin", 1.f, 3, 3 }, { "jelly", 1.f, 1, 1 } }, p.x + 1.2f, p.y + 0.4f, 0.f);
		Drop g;
		g.exp = true;
		g.count = 3;
		for (int i = 0; i < 4; ++i)
		{
			g.x = p.x + 0.8f + i * 0.3f;
			g.y = p.y + 1.0f - i * 0.2f;
			g.z = 10.f + i * 8.f;
			m_Drops.push_back(g);
		}
		break;
	}
	case 2: // character window with pending points
		m_P.level = 4;
		m_P.exp = 70;
		m_P.points = 9;
		m_P.gold = 86;
		m_P.AddItem("jelly", 6);
		m_P.AddItem("spore", 3);
		m_P.AddItem("leather", 1);
		m_P.AddItem("herb", 2);
		m_Pending[ATTR_STR] = 2;
		m_Pending[ATTR_VIT] = 1;
		m_Overlay = Overlay::Stats;
		m_OverlayT = 1.f;
		m_MenuRow = 1;
		break;
	case 3: // level-up moment
		m_P.level = 2;
		m_P.exp = ExpToNext(2) - 1;
		m_HintLevelUp = true;
		AddExp(4);
		for (Effect& e : m_Effects)
			e.t = e.life * 0.25f;
		break;
	case 4: // level clear
		m_P.level = 5;
		m_P.attr[ATTR_STR] = 11;
		m_P.attr[ATTR_DEX] = 7;
		m_P.attr[ATTR_VIT] = 8;
		m_P.attr[ATTR_LUK] = 6;
		m_P.gold = 214;
		m_Kills["slime"] = 21;
		m_Kills["mushroom"] = 9;
		m_Kills["boar"] = 4;
		m_GoldEarned = 214;
		m_ItemsEarned = 17;
		m_ChestsOpened = 2;
		m_PlayTime = 497.f;
		m_StatsApplied = true;
		m_Cleared = true;
		m_Overlay = Overlay::Result;
		m_OverlayT = 2.f;
		break;
	case 5: // boar charge telegraph
		if (Monster* m = nearest("boar"))
		{
			p.x = m->x - 2.6f;
			p.y = m->y + 2.2f;
			if (m_World.Blocked(p.x, p.y, PLAYER_RADIUS))
			{
				p.x = m->x;
				p.y = m->y + 1.5f;
			}
			const float dx = p.x - m->x, dy = p.y - m->y, d = Len(dx, dy);
			m->state = MState::Windup;
			m->dirX = dx / d;
			m->dirY = dy / d;
			m->stateT = m->def->windup * 0.45f;
			m->faceLeft = true;
		}
		break;
	case 6: // bridge / water
	{
		const Sprite* bx = m_Ctx.atlas.Find("bridge_x"), *by = m_Ctx.atlas.Find("bridge_y");
		for (const WorldObject& o : m_World.Objects())
		{
			if (o.sprite == bx || o.sprite == by)
			{
				p.x = o.x;
				p.y = o.y;
				break;
			}
		}
		break;
	}
	case 7: // pause menu
		m_Overlay = Overlay::Pause;
		m_OverlayT = 1.f;
		break;
	case 8: // elite king slime
		if (Monster* m = nearest("king"))
		{
			p.x = m->x - 2.2f;
			p.y = m->y + 1.8f;
			if (m_World.Blocked(p.x, p.y, PLAYER_RADIUS))
			{
				p.x = m->x;
				p.y = m->y + 2.f;
			}
			m->hpShow = 5.f;
			m->hp = m->def->hp * 0.64f;
		}
		break;
	case 9: // PK duel outside the camp: a red-named player killer closes in
	{
		m_P.level = 4;
		for (Actor& a : m_Actors)
		{
			if (a.local || a.style != BotStyle::Pker)
				continue;
			p.x = m_Layout.spawn.x + 0.5f + 8.f;
			p.y = m_Layout.spawn.y + 1.0f;
			for (int i = 0; i < 20 && m_World.Blocked(p.x, p.y, PLAYER_RADIUS); ++i)
				p.y += 0.5f;
			a.x = p.x + 1.3f;
			a.y = p.y - 0.4f;
			a.foe = 0;
			a.foeT = 20.f;
			a.mind = BotMind::Engage;
			a.hostileT = 30.f;
			a.hpTrail = 0.8f;
			a.prog.hp = a.prog.Stats().maxHp * 0.7f;
			m_P.hp = m_P.Stats().maxHp * 0.55f;
			p.pkMode = true;
			break;
		}
		break;
	}
	default:
		break;
	}
	WorldView::Follow(m_Cam, p.x, p.y, 0.f, true);
}

// ---------------------------------------------------------------------------
// monitoring
// ---------------------------------------------------------------------------
void FieldScene::ReportZones(JsonWriter& w) const
{
	static const char* const STATE_NAMES[] = {
		"idle", "wander", "chase", "windup", "attack", "recover", "stunned", "return", "dying", "dead" };

	struct TypeCount { int total = 0, alive = 0, engaged = 0; };
	std::map<std::string, TypeCount> types;
	int alive = 0, engaged = 0, elitesAlive = 0;
	for (const Monster& m : m_Monsters)
	{
		TypeCount& t = types[m.def->id];
		++t.total;
		const bool isAlive = m.state != MState::Dying && m.state != MState::Dead;
		const bool isEngaged = m.state == MState::Chase || m.state == MState::Windup || m.state == MState::Attack;
		if (isAlive)
		{
			++t.alive;
			++alive;
			if (m.def->elite)
				++elitesAlive;
		}
		if (isEngaged)
		{
			++t.engaged;
			++engaged;
		}
	}
	int kills = 0;
	for (const auto& k : m_Kills)
		kills += k.second;

	w.BeginObject();
	w.Field("id", FIELD_ZONE).Field("name", L"뒷산 사냥터").Field("kind", "field").Field("active", true)
		.Field("seed", m_Seed);
	w.Key("summary").BeginObject()
		.Field("npcs", 0)
		.Field("mobs", (int)m_Monsters.size())
		.Field("mobs_alive", alive)
		.Field("mobs_dead", (int)m_Monsters.size() - alive)
		.Field("mobs_engaged", engaged)
		.Field("elites_alive", elitesAlive)
		.Field("kills", kills)
		.Field("chests", (int)m_Chests.size())
		.Field("chests_opened", m_ChestsOpened)
		.Field("drops_on_ground", (int)m_Drops.size())
		.Field("play_time", (double)m_PlayTime)
		.Field("goal_level", m_GoalLevel)
		.Field("cleared", m_Cleared)
		.EndObject();
	w.Key("player").BeginObject()
		.Field("x", (double)Me().x)
		.Field("y", (double)Me().y)
		.Field("dead", Me().deadT >= 0.f)
		.Field("karma", m_P.karma)
		.Field("pk_mode", Me().pkMode)
		.Field("safe_zone", Me().inSafe)
		.EndObject();

	static const char* const MIND_NAMES[] = { "hunt", "engage", "retreat", "wander" };
	static const char* const STYLE_NAMES[] = { "peaceful", "pker", "guard" };
	w.Key("adventurers").BeginArray();
	for (const Actor& a : m_Actors)
	{
		if (a.local)
			continue;
		w.BeginObject()
			.Field("name", a.name)
			.Field("style", STYLE_NAMES[(int)a.style])
			.Field("mind", MIND_NAMES[(int)a.mind])
			.Field("level", a.prog.level)
			.Field("hp", (double)a.prog.hp)
			.Field("max_hp", a.prog.Stats().maxHp)
			.Field("karma", a.prog.karma)
			.Field("purple", Purple(a))
			.Field("dead", !Alive(a))
			.Field("x", (double)a.x)
			.Field("y", (double)a.y)
			.EndObject();
	}
	w.EndArray();

	w.Key("mob_types").BeginArray();
	for (const std::string& id : m_Ctx.rpg.MonsterOrder())
	{
		auto it = types.find(id);
		if (it == types.end())
			continue;
		const MonsterDef* def = m_Ctx.rpg.Monster(id);
		w.BeginObject()
			.Field("id", id)
			.Field("name", def ? def->name : std::wstring())
			.Field("level", def ? def->level : 0)
			.Field("elite", def ? def->elite : false)
			.Field("total", it->second.total)
			.Field("alive", it->second.alive)
			.Field("engaged", it->second.engaged)
			.Field("kills", m_Kills.count(id) ? m_Kills.at(id) : 0)
			.EndObject();
	}
	w.EndArray();

	w.Key("mobs").BeginArray();
	for (const Monster& m : m_Monsters)
	{
		w.BeginObject()
			.Field("type", m.def->id)
			.Field("state", STATE_NAMES[(int)m.state])
			.Field("hp", (double)m.hp)
			.Field("max_hp", (double)m.def->hp)
			.Field("x", (double)m.x)
			.Field("y", (double)m.y);
		if (m.state == MState::Dead)
			w.Field("respawn_in", (double)std::max(0.f, m.respawnT));
		w.EndObject();
	}
	w.EndArray();
	w.EndObject();
}
