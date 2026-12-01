#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>

// Player-vs-player rules (safe zone, PK mode, purple/red names, karma, death drops) and the
// bot adventurers that share the hunting field with the player.
//
// Rules in short:
//  - Inside a village (safe zone), or below Lv.3, adventurers cannot hurt each other.
//  - Ordinary villagers can be attacked anywhere, villages included; special NPCs (authored
//    dialogue or their own art) never. Village guards turn on whoever attacks their village.
//  - PK mode (P) lets you attack anyone allowed above. Without it you may only hit back at
//    someone who attacked you (self-defense).
//  - Hitting an innocent player turns your name purple for a while; killing one costs karma,
//    and a negative karma is a red name (chaotic) that anyone may hunt without penalty.
//  - Dying to a player drops part of your gold (more when red, plus maybe an item).
//    Hunting monsters slowly restores a red player's karma.

namespace
{
	const float PURPLE_TIME = 30.f;
	const float FOE_TIME = 20.f;          // self-defense window after being hit
	const int KARMA_PER_KILL = 100;
	const int KARMA_BOUNTY = 20;
	const int KARMA_MIN = -1000;
	const int KARMA_MAX = 500;
	const float BOT_SPEED = 3.0f;         // tiles/s, close to the player's walking speed
	const float BOT_POTION_HEAL = 0.4f;
	const float GOLD_DROP = 0.1f;
	const float GOLD_DROP_RED = 0.3f;

	const Color C_PK_RED = Color::Rgb(255, 92, 84);
	const Color C_PK_PURPLE = Color::Rgb(206, 128, 255);
	const Color C_PK_INFO = Color::Rgb(200, 200, 214);
	const Color C_PK_GOOD = Color::Rgb(130, 200, 255);
	const Color C_PK_GOLD = Color::Rgb(255, 214, 110);
	const Color C_PK_HEAL = Color::Rgb(128, 236, 128);

	float Len(float x, float y) { return std::sqrt(x * x + y * y); }

	struct BotSeed
	{
		const wchar_t* name;
		int style;                     // 0 peaceful, 1 player killer, 2 guard (WorldScene::BotStyle)
		int levelOffset;               // relative to the player
		int minLevel;
		float weights[ATTR_COUNT];     // how stat points are spread
		Color tint;
		int karma;
	};

	const BotSeed BOT_SEEDS[] = {
		{ L"바람검객", 0, 0, 1, { 1.f, 2.f, 1.f, 0.5f }, Color(0.84f, 0.92f, 1.f, 1.f), 0 },
		{ L"버섯사냥꾼", 0, 1, 2, { 2.f, 0.5f, 1.f, 1.f }, Color(0.88f, 1.f, 0.84f, 1.f), 0 },
		{ L"붉은늑대", 1, 1, 3, { 2.f, 1.f, 1.f, 0.5f }, Color(1.f, 0.76f, 0.76f, 1.f), -150 },
		{ L"수호기사", 2, 2, 4, { 1.f, 0.5f, 2.f, 0.5f }, Color(1.f, 0.95f, 0.78f, 1.f), 120 },
	};
}

// ---------------------------------------------------------------------------
// rules
// ---------------------------------------------------------------------------
bool WorldScene::InSafeZone(float x, float y) const
{
	return VillageAt(x, y) >= 0;
}

bool WorldScene::CanAttack(const Actor& a, const Actor& t) const
{
	if (&a == &t || !Alive(a) || !Alive(t) || Hidden(t))
		return false;                                        // asleep indoors
	if (IsSpecial(t))
		return false;                                        // story characters are never fair game
	const bool fighting = a.foe == Index(t) && a.foeT > 0.f;
	if (IsNpc(t))
		return IsNpc(a) ? fighting : (a.pkMode || fighting); // villagers: anywhere, but only on purpose
	if (IsNpc(a))
		return fighting;                                     // a guard after whoever hurt the village
	if (InSafeZone(a.x, a.y) || InSafeZone(t.x, t.y))
		return false;
	if (Prog(a).level < PK_MIN_LEVEL || Prog(t).level < PK_MIN_LEVEL)
		return false;
	if (a.pkMode)
		return true;
	// self-defense: hit back at a flagged player who is fighting you
	return a.foe == Index(t) && a.foeT > 0.f && Flagged(t);
}

Color WorldScene::NameColor(const Actor& a) const
{
	if (Red(a))
		return C_PK_RED;
	if (Purple(a))
		return C_PK_PURPLE;
	return Color(0.96f, 0.96f, 1.f, 1.f);
}

void WorldScene::TogglePkMode()
{
	Actor& me = Me();
	if (!me.pkMode && m_P.level < PK_MIN_LEVEL)
	{
		m_Toasts.Push(L"PK 모드는 Lv." + std::to_wstring(PK_MIN_LEVEL) + L"부터 켤 수 있습니다", C_PK_INFO);
		return;
	}
	me.pkMode = !me.pkMode;
	if (me.pkMode)
		m_Toasts.Push(L"PK 모드 ON · 다른 모험가와 주민도 공격합니다 (무고한 상대는 성향 하락)", C_PK_RED, m_Ctx.atlas.Find("icon_sword"));
	else
		m_Toasts.Push(L"PK 모드 OFF · 반격만 가능합니다", C_PK_GOOD);
}

void WorldScene::OnPkHit(Actor& attacker, Actor& victim)
{
	const int ai = Index(attacker);
	if (!Flagged(victim))
	{
		if (attacker.local && !Purple(attacker) && !Red(attacker))
			m_Toasts.Push(IsNpc(victim) ? L"무고한 주민을 공격했습니다 · 보라색 이름 (30초) · 자경단이 달려옵니다"
				: L"무고한 플레이어를 공격했습니다 · 보라색 이름 (30초)", C_PK_PURPLE);
		attacker.hostileT = PURPLE_TIME;
	}
	if (victim.local && (victim.foe != ai || victim.foeT <= 0.f))
		m_Toasts.Push(attacker.name + L"이(가) 공격해 옵니다!  반격할 수 있습니다", C_PK_RED, m_Ctx.atlas.Find("icon_sword"));
	victim.foe = ai;
	victim.foeT = FOE_TIME;
	if (attacker.foe < 0 || attacker.foeT <= 0.f)
	{
		attacker.foe = Index(victim);
		attacker.foeT = FOE_TIME;
	}
}

void WorldScene::OnPkKill(Actor& killer, Actor& victim, bool victimWasFlagged)
{
	PlayerProgress& kp = Prog(killer);
	const bool victimRed = Red(victim);
	const int before = kp.karma;
	if (!victimWasFlagged)
	{
		kp.karma = std::max(KARMA_MIN, kp.karma - KARMA_PER_KILL);
		killer.hostileT = PURPLE_TIME;
	}
	else if (victimRed)
		kp.karma = std::min(KARMA_MAX, kp.karma + KARMA_BOUNTY);
	if (killer.foe == Index(victim))
		killer.foe = -1;
	DropOnDeath(victim);

	if (killer.local)
	{
		if (!victimWasFlagged)
			m_Toasts.Push(victim.name + L"을(를) 쓰러뜨렸습니다 · 성향 " + std::to_wstring(kp.karma - before) +
				(before >= 0 && kp.karma < 0 ? L"  (카오틱)" : L""), C_PK_RED);
		else
			m_Toasts.Push((victimRed ? L"현상범 " : L"") + victim.name + L"을(를) 처치했습니다" +
				(victimRed ? L" · 성향 +" + std::to_wstring(kp.karma - before) : std::wstring()), C_PK_GOOD);
	}
	else if (!victim.local && Len(victim.x - Me().x, victim.y - Me().y) < 14.f)
		m_Toasts.Push(killer.name + L"이(가) " + victim.name + L"을(를) 쓰러뜨렸습니다", C_PK_INFO);
	if (victim.local && victim.lostGold > 0)
		m_Toasts.Push(std::to_wstring(victim.lostGold) + L" G를 떨어뜨렸습니다", C_PK_GOLD, m_Ctx.atlas.Find("item_coin"));

	JsonWriter e = m_Ctx.monitor.BeginEvent("pk.kill");
	e.Field("zone", "field.backhill").Field("killer", killer.name).Field("victim", victim.name)
		.Field("victim_flagged", victimWasFlagged).Field("killer_karma", kp.karma).Field("gold_dropped", victim.lostGold);
	m_Ctx.monitor.Send(e);
}

void WorldScene::DropOnDeath(Actor& victim)
{
	PlayerProgress& pr = Prog(victim);
	const bool red = Red(victim);
	const ItemDef* coin = m_Ctx.rpg.Item("coin");
	const int value = coin ? std::max(1, coin->value) : 1;
	const int coins = (int)(pr.gold * (red ? GOLD_DROP_RED : GOLD_DROP)) / value;
	if (coins > 0)
	{
		victim.lostGold = coins * value;
		pr.gold -= victim.lostGold;
		SpawnDrops({ { "coin", 1.f, coins, coins } }, victim.x, victim.y, 0.f);
	}

	// a chaotic player may also lose half of one inventory stack
	if (!red || pr.inventory.empty() || Rand01() > 0.5f)
		return;
	const InventorySlot slot = pr.inventory[(size_t)(Rand01() * pr.inventory.size()) % pr.inventory.size()];
	const int count = std::max(1, slot.count / 2);
	for (int i = 0; i < count; ++i)
		pr.Consume(slot.item);
	SpawnDrops({ { slot.item, 1.f, count, count } }, victim.x, victim.y, 0.f);
	if (victim.local)
		if (const ItemDef* item = m_Ctx.rpg.Item(slot.item))
			m_Toasts.Push(item->name + L" ×" + std::to_wstring(count) + L"을(를) 떨어뜨렸습니다", C_PK_RED, m_Ctx.atlas.Find(item->icon));
}

// ---------------------------------------------------------------------------
// bot adventurers
// ---------------------------------------------------------------------------
void WorldScene::SpawnBots()
{
	const int count = (int)(sizeof(BOT_SEEDS) / sizeof(BOT_SEEDS[0]));
	for (int i = 0; i < count; ++i)
	{
		const BotSeed& s = BOT_SEEDS[i];
		Actor a;
		a.kind = ActorKind::Bot;
		a.sprites = m_PlayerSprites;
		a.seed = i;
		a.name = s.name;
		a.style = (BotStyle)s.style;
		a.tint = s.tint;
		a.pkMode = a.style != BotStyle::Peaceful;
		a.prog = PlayerProgress();
		a.prog.level = std::max(s.minLevel, std::min(99, m_P.level + s.levelOffset));
		a.prog.points = (a.prog.level - 1) * 3;
		a.prog.karma = s.karma;
		a.prog.gold = 30 + (int)(Rand01() * 120.f);
		BotSpendPoints(a);
		a.prog.hp = (float)a.prog.Stats().maxHp;
		a.potions = 3;

		// spread around the hub's plaza so they set off in different directions
		const float ang = (i + Rand01() * 0.5f) / count * 2.f * 3.14159265f;
		const Vec2 c = m_Layout.villages.empty() ? m_Layout.start : m_Layout.villages[0].center;
		a.x = m_Layout.start.x;
		a.y = m_Layout.start.y;
		for (float r = 8.f; r > 2.5f; r -= 0.5f)
		{
			const float x = c.x + std::cos(ang) * r, y = c.y + std::sin(ang) * r;
			if (!m_World.Blocked(x, y, PLAYER_RADIUS))
			{
				a.x = x;
				a.y = y;
				break;
			}
		}
		a.facing = Facing::Down;
		a.thinkT = Rand01() * 1.5f;
		a.inSafe = InSafeZone(a.x, a.y);
		m_Actors.push_back(a);
	}
}

void WorldScene::BotSpendPoints(Actor& a)
{
	const BotSeed& s = BOT_SEEDS[std::max(0, a.seed)];
	while (a.prog.points > 0)
	{
		// raise whichever attribute lags furthest behind its weight
		int best = 0;
		for (int i = 1; i < ATTR_COUNT; ++i)
			if (a.prog.attr[i] / s.weights[i] < a.prog.attr[best] / s.weights[best])
				best = i;
		++a.prog.attr[best];
		--a.prog.points;
	}
}

int WorldScene::NearestMonsterFor(const Actor& a, float maxDist) const
{
	int best = -1;
	float bestSq = maxDist * maxDist;
	const int c0x = std::max(0, (int)std::floor((a.x - maxDist) / World::CHUNK));
	const int c1x = std::min(m_GridN - 1, (int)std::floor((a.x + maxDist) / World::CHUNK));
	const int c0y = std::max(0, (int)std::floor((a.y - maxDist) / World::CHUNK));
	const int c1y = std::min(m_GridN - 1, (int)std::floor((a.y + maxDist) / World::CHUNK));
	for (int gy = c0y; gy <= c1y; ++gy)
	{
		for (int gx = c0x; gx <= c1x; ++gx)
		{
			for (int mi : m_MonsterGrid[(size_t)gy * m_GridN + gx])
			{
				const Monster& m = m_Monsters[mi];
				if (m.state == MState::Dying || m.state == MState::Dead || m.spawnFx > 0.4f)
					continue;
				if (mi == a.ignoreMon && a.ignoreT > 0.f)
					continue;
				// stay away from monsters far above our level, elites only when clearly stronger
				if (m.def->level > a.prog.level + 2 || (m.def->elite && a.prog.level <= m.def->level))
					continue;
				const float dx = m.x - a.x, dy = m.y - a.y;
				if (std::fabs(dx) > maxDist || std::fabs(dy) > maxDist)
					continue;
				const float dSq = dx * dx + dy * dy;
				if (dSq < bestSq)
				{
					bestSq = dSq;
					best = mi;
				}
			}
		}
	}
	return best;
}

void WorldScene::BotPickTargets(Actor& a)
{
	const DerivedStats st = a.prog.Stats();
	const float hpFrac = a.prog.hp / std::max(1, st.maxHp);

	// 1. run back to the camp when the fight is going badly
	if (a.mind == BotMind::Retreat)
	{
		if (hpFrac < 0.85f && !(a.inSafe && hpFrac > 0.6f && a.calmT > 4.f))
			return;
		a.mind = BotMind::Wander;
	}
	if (hpFrac < 0.2f || (hpFrac < 0.3f && a.potions == 0))
	{
		a.mind = BotMind::Retreat;
		a.monTarget = -1;
		return;
	}

	// 2. keep fighting the current foe while the rules allow it
	if (a.foe >= 0)
	{
		const Actor& f = m_Actors[a.foe];
		if (a.foeT > 0.f && CanAttack(a, f) && Len(f.x - a.x, f.y - a.y) < 12.f)
		{
			a.mind = BotMind::Engage;
			if (a.pkMode)
				a.foeT = std::max(a.foeT, 6.f);
			return;
		}
		a.foe = -1;
	}

	// 3. look for a victim (player killer) or a criminal (guard)
	if (a.style != BotStyle::Peaceful && hpFrac > 0.6f)
	{
		int best = -1;
		float bestD = a.style == BotStyle::Guard ? 10.f : 8.f;
		for (const Actor& t : m_Actors)
		{
			if (std::fabs(t.x - a.x) > bestD || std::fabs(t.y - a.y) > bestD || !CanAttack(a, t))
				continue;
			if (IsNpc(t) && (a.style != BotStyle::Pker || InSafeZone(t.x, t.y)))
				continue;   // a player killer waylays lone travellers, but not inside a village
			if (a.style == BotStyle::Guard && !Flagged(t))
				continue;
			if (a.style == BotStyle::Pker && (Prog(t).level > a.prog.level + 1 || Rand01() > 0.12f))
				continue;
			const float d = Len(t.x - a.x, t.y - a.y);
			if (d < bestD)
			{
				bestD = d;
				best = Index(t);
			}
		}
		if (best >= 0)
		{
			a.foe = best;
			a.foeT = 15.f;
			a.mind = BotMind::Engage;
			if (m_Actors[best].local)
				m_Toasts.Push(a.name + L"이(가) 당신을 노리고 있습니다!", a.style == BotStyle::Guard ? C_PK_GOOD : C_PK_RED);
			return;
		}
	}

	// 4. hunt monsters
	if (a.monTarget >= 0)
	{
		const Monster& m = m_Monsters[a.monTarget];
		if (m.state != MState::Dying && m.state != MState::Dead && Len(m.x - a.x, m.y - a.y) < 16.f)
		{
			a.mind = BotMind::Hunt;
			return;
		}
		a.monTarget = -1;
	}
	a.monTarget = NearestMonsterFor(a, 14.f);
	if (a.monTarget >= 0)
	{
		a.mind = BotMind::Hunt;
		return;
	}

	// 5. roam somewhere new
	if (a.mind != BotMind::Wander || Len(a.wanderX - a.x, a.wanderY - a.y) < 0.6f)
	{
		a.wanderX = a.x;
		a.wanderY = a.y;
		for (int attempt = 0; attempt < 12; ++attempt)
		{
			const float ang = Rand01() * 2.f * 3.14159265f, r = 6.f + Rand01() * 10.f;
			const float tx = a.x + std::cos(ang) * r, ty = a.y + std::sin(ang) * r;
			if (m_World.TileOpen((int)tx, (int)ty))
			{
				a.wanderX = tx;
				a.wanderY = ty;
				break;
			}
		}
	}
	a.mind = BotMind::Wander;
}

void WorldScene::UpdateBot(Actor& a, float dt)
{
	const DerivedStats st = a.prog.Stats();
	const float hpFrac = a.prog.hp / std::max(1, st.maxHp);
	a.thinkT -= dt;
	a.swingCd = std::max(0.f, a.swingCd - dt);
	a.ignoreT = std::max(0.f, a.ignoreT - dt);

	if (hpFrac < 0.4f && a.potions > 0 && a.potionCd <= 0.f)
	{
		--a.potions;
		a.potionCd = 6.f;
		const float heal = st.maxHp * BOT_POTION_HEAL;
		a.prog.hp = std::min((float)st.maxHp, a.prog.hp + heal);
		AddText(L"+" + std::to_wstring((int)heal), a.x, a.y, 80.f, C_PK_HEAL, 0);
		Burst(a.x, a.y, 30.f, 8, C_PK_HEAL, 2.5f, 2.4f);
	}

	if (a.thinkT <= 0.f)
	{
		a.thinkT = 0.3f + Rand01() * 0.3f;   // human-ish reaction time
		BotPickTargets(a);
	}
	AdvanceAttack(a, dt);

	// where to go and whether to swing on arrival
	float tx = a.x, ty = a.y, range = 0.5f;
	bool strike = false;
	switch (a.mind)
	{
	case BotMind::Engage:
		if (a.foe >= 0)
		{
			tx = m_Actors[a.foe].x;
			ty = m_Actors[a.foe].y;
			range = ATTACK_RANGE * 0.75f;
			strike = CanAttack(a, m_Actors[a.foe]);
		}
		break;
	case BotMind::Hunt:
		if (a.monTarget >= 0)
		{
			const Monster& m = m_Monsters[a.monTarget];
			tx = m.x;
			ty = m.y;
			range = ATTACK_RANGE * 0.7f + m.def->radius * 0.5f;
			strike = m.state != MState::Dying && m.state != MState::Dead;
		}
		break;
	case BotMind::Retreat:
		tx = m_Layout.start.x;
		ty = m_Layout.start.y;
		range = 1.2f;
		break;
	case BotMind::Wander:
		tx = a.wanderX;
		ty = a.wanderY;
		break;
	}

	const float dx = tx - a.x, dy = ty - a.y;
	const float d = Len(dx, dy);
	a.moving = false;
	if (d > range)
	{
		const float speed = BOT_SPEED * st.moveSpeed * (a.attackT >= 0.f ? 0.35f : 1.f);
		const float step = std::min(d, speed * dt);
		bool blocked = false;
		MoveActor(a, dx / d * step, dy / d * step, &blocked);
		a.moving = true;
		a.animT += dt;
		if (a.attackT < 0.f)
		{
			float sdx, sdy;
			WorldView::WorldDeltaToScreen(dx, dy, sdx, sdy);
			a.facing = WorldView::FacingFromScreen(sdx, sdy);
		}
		a.stuckT = blocked ? a.stuckT + dt : std::max(0.f, a.stuckT - dt);
		if (a.stuckT > 1.f)
		{
			// a straight line does not reach it: give up on this target for a while
			a.stuckT = 0.f;
			if (a.mind == BotMind::Hunt)
			{
				a.ignoreMon = a.monTarget;
				a.ignoreT = 8.f;
				a.monTarget = -1;
			}
			else if (a.mind == BotMind::Engage)
				a.foe = -1;
			a.mind = BotMind::Wander;
			a.wanderX = a.x;
			a.wanderY = a.y;
			a.thinkT = 0.f;
		}
	}
	else
	{
		a.animT = 0.f;
		if (strike && a.attackT < 0.f && a.swingCd <= 0.f)
		{
			float sdx, sdy;
			WorldView::WorldDeltaToScreen(dx, dy, sdx, sdy);
			StartAttack(a, sdx, sdy);
			a.swingCd = 0.1f + Rand01() * 0.35f;
		}
	}
}
