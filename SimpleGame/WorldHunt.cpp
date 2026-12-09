#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

// Village hunters: the world does not wait for the player.
// Guards, young people and woodcutters go out by day in small parties, hunt the monsters around
// their village, earn experience and level up exactly like an adventurer does (PlayerProgress).
// Left alone long enough, a village's hunters outgrow the player; the villages hear about it
// (rumor "hunter_rise"), feel safer when monsters near them are cleared ("monster_hunt"), and a
// hunter who falls is replaced by a newcomer who starts over from nothing.
// Everything here runs on the same fixed tick and Rand01() stream as the rest of the simulation,
// so replays stay deterministic. Design: docs/world_design.md 6.6.

namespace
{
	const float HUNT_RANGE = 34.f;         // prey this far from the village edge, no farther
	const float HUNT_SIGHT = 18.f;         // next target while already out
	const float HUNT_RUN = 2.5f;           // tiles/s while closing in
	const float HUNT_RETREAT = 0.4f;       // health fraction at which a hunter heads home
	const float HUNT_READY = 0.8f;         // health fraction needed to set out
	const float PARTY_RANGE = 9.f;         // companions this close share the experience
	const float NEAR_HOME = 25.f;          // kills this close to the village become a rumor there
	const float SURPASS_TOAST_GAP = 45.f;  // seconds between "outgrew you" toasts
	const float HUNT_EXP_SCALE = 1.5f;     // hunting is their living: they learn faster than they would by chance

	// Some people are born for it. Fixed by who they are (id) and which generation, so it needs no
	// save field and stays the same on replay: 1.0 (ordinary) .. 2.5 (a natural).
	float Talent(const std::string& id, int generation)
	{
		uint32_t h = 2166136261u;
		for (char c : id)
			h = (h ^ (uint8_t)c) * 16777619u;
		h ^= (uint32_t)generation * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		return 1.f + (float)(h % 1000u) / 1000.f * 1.5f;
	}

	float Len(float x, float y) { return std::sqrt(x * x + y * y); }


	const wchar_t* const BACK_HOME[] = { L"오늘 사냥은 여기까지!", L"수확이 괜찮았어.", L"슬슬 돌아가 볼까." };
	const wchar_t* const WOUNDED[] = { L"으윽… 일단 돌아가자.", L"이러다 큰일 나겠어!", L"후퇴! 후퇴!" };
	const wchar_t* const LEVEL_UP[] = { L"몸이 가벼워졌어!", L"힘이 솟는다!", L"점점 손에 익는걸." };
}

bool WorldScene::IsHunter(const Npc& n) const
{
	return !n.special && !n.stationary &&
		(n.role == NpcRole::Guard || n.role == NpcRole::Youth || n.role == NpcRole::Woodcutter);
}

// Out for a hunt? Only by day, rested, at home, and never both guards of a village at once.
bool WorldScene::WantsHunt(const Npc& n, const Actor& a) const
{
	if (!IsHunter(n) || n.away || n.huntCd > 0.f || !Alive(a) || n.indoors)
		return false;
	const int phase = Phase();
	if (phase != PHASE_MORNING && phase != PHASE_DAY)
		return false;
	if (a.prog.hp < a.prog.Stats().maxHp * HUNT_READY)
		return false;
	if (n.role == NpcRole::Guard)
		for (const Npc& o : m_Npcs)
			if (&o != &n && o.village == n.village && o.role == NpcRole::Guard && o.task == NpcTask::Hunt)
				return false;
	return true;
}

bool WorldScene::StartHunt(Npc& n, Actor& a, float budget, int target)
{
	const VillageLayout& home = m_Layout.villages[n.village];
	if (target < 0)
		target = NearestMonsterFor(a, HUNT_RANGE + home.radius);
	if (target < 0)
		return false;
	const Monster& m = m_Monsters[target];
	if (Len(m.x - home.center.x, m.y - home.center.y) > home.radius + HUNT_RANGE)
		return false;
	n.task = NpcTask::Hunt;
	n.huntT = budget;
	n.chatWith = -1;
	n.path.clear();
	n.pathIdx = 0;
	n.stuckT = 0.f;
	n.repathCd = 0.f;
	n.fearT = 0.f;
	a.monTarget = target;
	return true;
}

// whoever is standing around nearby comes along: hunters go out in parties of up to three
void WorldScene::RecruitHunters(const Npc& leader, float budget, int target)
{
	const Actor& la = m_Actors[leader.actor];
	int joined = 0;
	for (Npc& o : m_Npcs)
	{
		if (joined >= 2)
			break;
		if (&o == &leader || o.village != leader.village || (o.task != NpcTask::Idle && o.task != NpcTask::Walk))
			continue;
		Actor& oa = m_Actors[o.actor];
		if (std::fabs(oa.x - la.x) > 8.f || std::fabs(oa.y - la.y) > 8.f || !WantsHunt(o, oa))
			continue;
		if (StartHunt(o, oa, budget, target))
		{
			++joined;
			if (Rand01() < 0.5f)
				NpcSay(o, L"나도 갈게!", 2.f, false, false);
		}
	}
}

void WorldScene::EndHunt(Npc& n, Actor& a, bool wounded)
{
	a.monTarget = -1;
	n.huntCd = (wounded ? 60.f : 30.f) + Rand01() * 40.f;
	NpcGo(n, a, n.home, true);
	n.task = NpcTask::Walk;
	n.taskT = 120.f;
	n.linger = 2.f + Rand01() * 4.f;
	if (wounded)
		NpcSay(n, WOUNDED[(size_t)(Rand01() * 3) % 3], 2.5f, false, false);
	else if (Rand01() < 0.5f)
		NpcSay(n, BACK_HOME[(size_t)(Rand01() * 3) % 3], 2.5f, false, false);
}

// Bitten while minding their own business: a hunter does not run, it turns on the monster.
bool WorldScene::HuntDefend(Npc& n, Actor& a)
{
	if (!IsHunter(n) || n.indoors || !Alive(a) || n.task == NpcTask::Hunt || n.task == NpcTask::Defend)
		return false;
	int best = -1;
	float bestSq = 3.5f * 3.5f;
	for (size_t i = 0; i < m_Monsters.size(); ++i)
	{
		const Monster& m = m_Monsters[i];
		if (m.state == MState::Dying || m.state == MState::Dead)
			continue;
		const float dx = m.x - a.x, dy = m.y - a.y, dSq = dx * dx + dy * dy;
		if (dSq < bestSq)
		{
			bestSq = dSq;
			best = (int)i;
		}
	}
	if (best < 0 || !StartHunt(n, a, 20.f, best))
		return false;
	if (n.bubbleT <= 0.f)
		NpcSay(n, L"이 녀석이!", 1.8f, false, false);
	return true;
}

void WorldScene::UpdateHunt(Npc& n, Actor& a, float dt, bool think)
{
	n.huntT -= dt;
	const VillageLayout& home = m_Layout.villages[n.village];
	const float maxHp = (float)std::max(1, a.prog.Stats().maxHp);
	const bool wounded = a.prog.hp < maxHp * HUNT_RETREAT;
	const int phase = Phase();
	const bool late = phase == PHASE_EVENING || phase == PHASE_NIGHT;

	if (a.monTarget >= 0)
	{
		const Monster& m = m_Monsters[a.monTarget];
		if (m.state == MState::Dying || m.state == MState::Dead || m.spawnFx > 0.4f ||
			Len(m.x - home.center.x, m.y - home.center.y) > home.radius + HUNT_RANGE + 6.f)
			a.monTarget = -1;
	}
	if (wounded || ((n.huntT <= 0.f || late) && a.monTarget < 0))
	{
		EndHunt(n, a, wounded);
		return;
	}
	if (a.monTarget < 0)
	{
		if (!think)
			return;
		const int next = NearestMonsterFor(a, HUNT_SIGHT);
		if (next < 0 || Len(m_Monsters[next].x - home.center.x, m_Monsters[next].y - home.center.y) > home.radius + HUNT_RANGE)
		{
			EndHunt(n, a, false);   // nothing left nearby
			return;
		}
		a.monTarget = next;
		n.path.clear();
		n.pathIdx = 0;
	}

	// close in and swing: the same moves the guards use on an intruder (WorldNpc.cpp)
	// party members come at it from different sides instead of piling onto one spot
	const Monster& m = m_Monsters[a.monTarget];
	const float reach = ATTACK_RANGE * 0.75f + m.def->radius * 0.5f;
	const float side = (float)a.npc * 2.39996f;
	float gx = m.x + std::cos(side) * reach * 0.8f, gy = m.y + std::sin(side) * reach * 0.8f;
	if (m_World.Blocked(gx, gy, PLAYER_RADIUS))
	{
		gx = m.x;
		gy = m.y;
	}
	const float mdx = m.x - a.x, mdy = m.y - a.y, md = Len(mdx, mdy);
	const float dx = gx - a.x, dy = gy - a.y, d = std::max(0.001f, Len(dx, dy));
	if (md > reach || d > 0.35f)
	{
		const float speed = HUNT_RUN * a.prog.Stats().moveSpeed * (a.attackT >= 0.f ? 0.35f : 1.f);
		if (n.repathCd <= 0.f && LineWalkable({ a.x, a.y }, { m.x, m.y }))
		{
			n.path.clear();
			n.pathIdx = 0;
		}
		if (n.pathIdx < (int)n.path.size())
		{
			NpcFollow(n, a, dt, speed);
			if (n.repathCd <= 0.f)
			{
				FindPath({ a.x, a.y }, { m.x, m.y }, n.path);
				n.pathIdx = 0;
				n.repathCd = 0.7f;
			}
		}
		else
		{
			const float step = std::min(d, speed * dt);
			bool blocked = false;
			MoveActor(a, dx / d * step, dy / d * step, &blocked);
			a.moving = step > 0.001f;
			a.animT += dt;
			if (a.attackT < 0.f)
				NpcFace(a, md > reach ? gx : m.x, md > reach ? gy : m.y);
			n.stuckT = blocked ? n.stuckT + dt : std::max(0.f, n.stuckT - dt);
			if (n.stuckT > 0.3f && n.repathCd <= 0.f)
			{
				n.stuckT = 0.f;
				if (!FindPath({ a.x, a.y }, { m.x, m.y }, n.path))
				{
					a.ignoreMon = a.monTarget;   // cannot get there: pick another one
					a.ignoreT = 8.f;
					a.monTarget = -1;
				}
				n.pathIdx = 0;
				n.repathCd = 0.7f;
			}
		}
	}
	if (md <= reach && a.attackT < 0.f && a.swingCd <= 0.f)
	{
		NpcFace(a, m.x, m.y);
		float sdx, sdy;
		WorldView::WorldDeltaToScreen(mdx, mdy, sdx, sdy);
		StartAttack(a, sdx, sdy);
		a.swingCd = (0.55f + Rand01() * 0.4f) / a.prog.Stats().attackSpeed;
	}
	a.ignoreT = std::max(0.f, a.ignoreT - dt);
}

// A villager landed the killing blow (WorldScene::KillMonster): experience for the hunting party,
// and the news for whoever saw it.
void WorldScene::OnNpcKill(int killer, const Monster& m)
{
	Actor& k = m_Actors[killer];
	Npc& n = m_Npcs[k.npc];
	const MonsterDef& def = *m.def;
	++n.huntKills;
	NpcGainExp(k, (int)std::lround(def.exp * HUNT_EXP_SCALE * Talent(n.id, n.generation)));
	for (Npc& o : m_Npcs)
	{
		if (&o == &n || o.village != n.village || o.task != NpcTask::Hunt)
			continue;
		Actor& oa = m_Actors[o.actor];
		if (Alive(oa) && std::fabs(oa.x - m.x) < PARTY_RANGE && std::fabs(oa.y - m.y) < PARTY_RANGE)
			NpcGainExp(oa, std::max(1, (int)std::lround(def.exp * 0.5f * HUNT_EXP_SCALE * Talent(o.id, o.generation))));
	}
	if (n.task == NpcTask::Hunt && Rand01() < 0.25f && n.bubbleT <= 0.f)
		NpcSay(n, Rand01() < 0.5f ? L"한 마리 잡았다!" : L"좋았어!", 1.8f, false, false);

	RumorFact f;
	f.subject = killer;
	f.subjectName = k.name;
	if (def.elite)
	{
		f.type = "elite_slain";
		f.victimName = def.name;
		ReportFact(f, m.x, m.y, -1, false, 30.f);
		m_Toasts.Push(k.name + L"이(가) " + def.name + L"을(를) 쓰러뜨렸습니다!", Color::Rgb(255, 208, 84));
		return;
	}
	const VillageLayout& vl = m_Layout.villages[n.village];
	if (n.huntRumorCd <= m_Time && Len(m.x - vl.center.x, m.y - vl.center.y) - vl.radius < NEAR_HOME)
	{
		n.huntRumorCd = m_Time + 90.f;
		f.type = "monster_hunt";
		f.village = n.village;
		f.placeName = m_Def.villages[n.village].name;
		f.count = n.huntKills;
		ReportFact(f, m.x, m.y, -1, false, NEAR_HOME + 4.f);
	}
}

void WorldScene::NpcGainExp(Actor& a, int amount)
{
	const int before = a.prog.level;
	if (a.prog.AddExp(amount) <= 0)
		return;
	NpcSpendPoints(a);
	a.prog.hp = (float)a.prog.Stats().maxHp;
	Npc& n = m_Npcs[a.npc];
	const Actor& me = Me();
	if (std::fabs(a.x - me.x) < 16.f && std::fabs(a.y - me.y) < 16.f)
	{
		AddText(L"LEVEL UP!", a.x, a.y, 96.f, Color::Rgb(255, 222, 120), 1);
		Burst(a.x, a.y, 40.f, 14, Color::Rgb(255, 222, 120), 3.f, 2.6f);
	}
	if (n.bubbleT <= 0.f)
		NpcSay(n, LEVEL_UP[(size_t)(Rand01() * 3) % 3], 2.f, false, false);

	JsonWriter e = m_Ctx.monitor.BeginEvent("npc.level_up");
	e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("name", a.name)
		.Field("from", before).Field("level", a.prog.level).Field("kills", n.huntKills).Field("player_level", m_P.level);
	m_Ctx.monitor.Send(e);

	// outgrew the adventurer: the village starts talking about it
	if (!n.surpassed && a.prog.level > m_P.level && a.prog.level >= 3)
	{
		n.surpassed = true;
		RumorFact f;
		f.type = "hunter_rise";
		f.subject = Index(a);
		f.subjectName = a.name;
		f.village = n.village;
		f.placeName = m_Def.villages[n.village].name;
		f.count = n.huntKills;
		ReportFact(f, a.x, a.y, -1, false, 12.f);
		// told when it happens in front of you, or when the gap has become hard to ignore
		const bool near = std::fabs(a.x - me.x) < 20.f && std::fabs(a.y - me.y) < 20.f;
		if ((near || a.prog.level >= m_P.level + 2) && m_Time - m_SurpassToastT > SURPASS_TOAST_GAP)
		{
			m_SurpassToastT = m_Time;
			m_Toasts.Push(m_Def.villages[n.village].name + L"의 " + a.name + L"(Lv." + std::to_wstring(a.prog.level) +
				L")이(가) 당신보다 강해졌습니다.", Color::Rgb(255, 170, 90));
		}
	}
}

// guards lean on strength and toughness, young people on speed, woodcutters on raw strength
void WorldScene::NpcSpendPoints(Actor& a)
{
	const Npc& n = m_Npcs[a.npc];
	float w[ATTR_COUNT] = { 1.f, 0.5f, 0.8f, 0.25f };
	if (n.role == NpcRole::Youth)
	{
		w[ATTR_DEX] = 0.9f;
		w[ATTR_LUK] = 0.4f;
	}
	else if (n.role == NpcRole::Woodcutter)
	{
		w[ATTR_STR] = 1.3f;
		w[ATTR_DEX] = 0.3f;
	}
	while (a.prog.points > 0)
	{
		int best = 0;
		for (int i = 1; i < ATTR_COUNT; ++i)
			if ((a.prog.attr[i] + 1) / w[i] < (a.prog.attr[best] + 1) / w[best])
				best = i;
		++a.prog.attr[best];
		--a.prog.points;
	}
}
