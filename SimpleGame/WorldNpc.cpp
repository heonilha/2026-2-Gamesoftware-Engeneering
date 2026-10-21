#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>

#include "TextUtil.h"

// Villagers: who lives where, what they do all day, how they gossip, how they react to violence,
// carriers walking rumors between villages, talking to the player, and the rumor hooks.
// Design: docs/world_design.md

using namespace Ui;
using WorldView::FacingFromScreen;

namespace
{
	const float HW = WorldView::HW;
	const float HH = WorldView::HH;
	const float PI = 3.14159265f;

	const float NPC_SPEED = 1.35f;        // tiles/s, a stroll
	const float NPC_RUN = 2.8f;
	const float CARRIER_SPEED = 1.9f;
	const float RECOGNIZE_RANGE = 5.5f;   // witnesses closer than this know who did it
	const float CHAT_RANGE = 2.2f;
	const float OVERHEAR_RANGE = 6.5f;
	const float GUARD_CHASE = 12.f;       // how far past the village edge guards give chase
	const float SOCIAL_STEP = 0.4f;

	float Len(float x, float y) { return std::sqrt(x * x + y * y); }
	float Dist(const Vec2& a, const Vec2& b) { return Len(a.x - b.x, a.y - b.y); }

	const wchar_t* const SURNAMES[] = { L"김", L"이", L"박", L"최", L"정", L"강", L"조", L"윤", L"장", L"임",
		L"한", L"오", L"서", L"신", L"권", L"황", L"안", L"송", L"류", L"홍" };
	const wchar_t* const GIVEN[] = { L"민수", L"지훈", L"서연", L"하늘", L"도윤", L"수아", L"예준", L"지아",
		L"현우", L"은지", L"태호", L"소율", L"준서", L"다은", L"건우", L"유나", L"시우", L"하린" };
	const wchar_t* const SCREAMS[] = { L"으악!", L"사람 살려!", L"꺄악!", L"왜 이러세요!" };
	const wchar_t* const NODS[] = { L"그러게 말이에요.", L"정말요?", L"어머나…", L"에이, 설마.", L"그렇구먼." };

	const char* const FEMALE_LOOKS[] = { "farmer_b", "fisher_c", "merchant_b", "elder_a", "elder_c", "kid_b", "young_a", "young_c" };

	bool FemaleLook(const std::string& look)
	{
		for (const char* f : FEMALE_LOOKS)
			if (look == f)
				return true;
		return false;
	}

	struct SpecialPost
	{
		const char* id;
		bool stationary;
		bool carrier;
	};
	// Haetsal's named neighbours: the four with a post, the kid and Jiyoung who wander, and the
	// postman who carries letters (and rumors) between the villages.
	const SpecialPost SPECIALS[] = {
		{ "elder", true, false }, { "sohee", true, false }, { "deokbae", true, false }, { "sunja", true, false },
		{ "kid", false, false }, { "woman", false, false }, { "man", false, true },
	};
}

// ---------------------------------------------------------------------------
// population
// ---------------------------------------------------------------------------
std::wstring WorldScene::VillagerName(NpcRole role, bool female)
{
	const std::wstring sur = SURNAMES[(size_t)(Rand01() * 20) % 20];
	const std::wstring given = GIVEN[(size_t)(Rand01() * 18) % 18];
	switch (role)
	{
	case NpcRole::Farmer: return L"농부 " + sur + L"씨";
	case NpcRole::Fisher: return L"어부 " + sur + L"씨";
	case NpcRole::Merchant: return L"상인 " + sur + L"씨";
	case NpcRole::Carrier: return L"행상 " + sur + L"씨";
	case NpcRole::Woodcutter: return L"나무꾼 " + sur + L"씨";
	case NpcRole::Elder: return female ? sur + L"씨 할머니" : sur + L" 할아버지";
	case NpcRole::Kid: return L"꼬마 " + given;
	case NpcRole::Guard: return L"자경단 " + sur + L"씨";
	default: return sur + given;
	}
}

void WorldScene::SetupNpcStats(Actor& a, NpcRole role)
{
	a.prog = PlayerProgress();
	if (role == NpcRole::Guard)
	{
		// trained and armed: a real fight for an adventurer who attacks the village
		a.prog.level = 6;
		a.prog.attr[ATTR_STR] = 12;
		a.prog.attr[ATTR_DEX] = 6;
		a.prog.attr[ATTR_VIT] = 10;
		a.prog.attr[ATTR_LUK] = 3;
	}
	else
	{
		// ordinary people: a few hits are enough
		a.prog.level = 1;
		for (int i = 0; i < ATTR_COUNT; ++i)
			a.prog.attr[i] = 1;
		a.prog.attr[ATTR_VIT] = role == NpcRole::Kid ? 0 : 1;
	}
	a.prog.gold = 4 + (int)(Rand01() * 22.f);
	a.prog.hp = (float)a.prog.Stats().maxHp;
}

int WorldScene::AddNpc(int village, const std::string& look, NpcRole role, const std::wstring& name, const std::string& id, bool special)
{
	const VillageLayout& vl = m_Layout.villages[village];
	Npc n;
	n.village = village;
	n.id = id;
	n.look = look;
	n.role = role;
	n.special = special;
	n.female = FemaleLook(look);
	int sameVillage = 0;
	for (const Npc& o : m_Npcs)
		sameVillage += o.village == village;
	n.home = vl.houses.empty() ? vl.center : vl.houses[(size_t)sameVillage % vl.houses.size()].door;
	n.chatCd = 3.f + Rand01() * 10.f;
	n.taskT = Rand01() * 3.f;
	n.stayT = 30.f + Rand01() * 60.f;

	Actor a;
	a.kind = ActorKind::Npc;
	a.name = name;
	a.sprites = SpritesFor(look);
	SetupNpcStats(a, role);
	const float ang = Rand01() * 2.f * PI;
	a.x = n.home.x + std::cos(ang) * 0.8f;
	a.y = n.home.y + 0.6f + std::sin(ang) * 0.4f;
	if (m_World.Blocked(a.x, a.y, PLAYER_RADIUS))
	{
		a.x = vl.center.x + std::cos(ang) * 3.f;
		a.y = vl.center.y + std::sin(ang) * 3.f;
	}
	a.facing = Facing::Down;
	a.npc = (int)m_Npcs.size();
	n.actor = (int)m_Actors.size();
	m_Actors.push_back(a);
	m_Npcs.push_back(n);
	return a.npc;
}

void WorldScene::SpawnVillagers()
{
	const int V = (int)m_Def.villages.size();
	for (int v = 0; v < V; ++v)
	{
		const VillageDef& vd = m_Def.villages[v];
		const VillageLayout& vl = m_Layout.villages[v];
		int slots = m_Def.residents;
		if (v == 0)
		{
			for (const SpecialPost& sp : SPECIALS)
			{
				const SpeakerInfo* info = FindSpeaker(sp.id);
				const int ni = AddNpc(v, sp.id, sp.carrier ? NpcRole::Carrier : NpcRole::Special,
					info ? info->name : TextUtil::Utf8ToWide(sp.id), sp.id, true);
				Npc& n = m_Npcs[ni];
				Actor& a = m_Actors[n.actor];
				n.stationary = sp.stationary;
				const std::string id = sp.id;
				Vec2 post = vl.center;
				if (id == "elder") post = { vl.hall.x + 0.8f, vl.hall.y + 0.5f };
				else if (id == "sohee") post = { vl.shop.x + 1.f, vl.shop.y + 0.4f };
				else if (id == "deokbae") post = vl.farm;
				else if (id == "sunja") post = vl.pavilion;
				if ((post.x == 0.f && post.y == 0.f) || m_World.Blocked(post.x, post.y, PLAYER_RADIUS))
					post = { vl.center.x + 2.f, vl.center.y + 2.5f };
				n.post = post;
				n.postFacing = Facing::Down;
				if (n.stationary)
				{
					a.x = post.x;
					a.y = post.y;
				}
				--slots;
			}
		}
		std::vector<std::string> looks = vd.looks;
		std::shuffle(looks.begin(), looks.end(), m_Rng);
		for (int k = 0; k < slots; ++k)
		{
			std::string look;
			NpcRole role;
			if (k < vd.guards)
			{
				look = k % 2 == 0 ? "guard_a" : "guard_b";
				role = NpcRole::Guard;
			}
			else if (k < vd.guards + vd.carriers)
			{
				look = k % 2 == 0 ? "merchant_c" : "merchant_a";
				role = NpcRole::Carrier;
			}
			else
			{
				look = looks.empty() ? "young_a" : looks[(size_t)k % looks.size()];
				role = look.rfind("farmer", 0) == 0 ? NpcRole::Farmer
					: look.rfind("fisher", 0) == 0 ? NpcRole::Fisher
					: look.rfind("merchant", 0) == 0 ? NpcRole::Merchant
					: look.rfind("wood", 0) == 0 ? NpcRole::Woodcutter
					: look.rfind("elder", 0) == 0 ? NpcRole::Elder
					: look.rfind("kid", 0) == 0 ? NpcRole::Kid
					: NpcRole::Youth;
			}
			AddNpc(v, look, role, VillagerName(role, FemaleLook(look)), vd.id + "." + std::to_string(k), false);
		}
	}

	std::vector<RumorVillage> rv;
	for (const VillageDef& vd : m_Def.villages)
	{
		RumorVillage r;
		r.name = vd.name;
		r.gossip = vd.gossip;
		r.distort = vd.distort;
		r.memory = vd.memory;
		r.safety = vd.safety;
		r.cheer = vd.cheer;
		r.trust = vd.trust;
		r.residents = m_Def.residents;
		rv.push_back(r);
	}
	m_Rumors.Init(&m_Ctx.rumorDB, rv, (int)m_Npcs.size(), m_Layout.seed * 31u + 7u);
	for (size_t i = 0; i < m_Npcs.size(); ++i)
		m_Rumors.SetNpc((int)i, m_Npcs[i].village, true);
}

// ---------------------------------------------------------------------------
// places
// ---------------------------------------------------------------------------
int WorldScene::VillageAt(float x, float y) const
{
	for (size_t v = 0; v < m_Layout.villages.size(); ++v)
	{
		const VillageLayout& vl = m_Layout.villages[v];
		if (Len(x - vl.center.x, y - vl.center.y) < vl.radius)
			return (int)v;
	}
	return -1;
}

int WorldScene::NearestVillage(float x, float y) const
{
	int best = -1;
	float bestD = 1e9f;
	for (size_t v = 0; v < m_Layout.villages.size(); ++v)
	{
		const float d = Len(x - m_Layout.villages[v].center.x, y - m_Layout.villages[v].center.y);
		if (d < bestD)
		{
			bestD = d;
			best = (int)v;
		}
	}
	return best;
}

std::wstring WorldScene::PlaceName(float x, float y) const
{
	const int v = VillageAt(x, y);
	if (v >= 0)
		return m_Def.villages[v].name;
	const int n = NearestVillage(x, y);
	if (n < 0)
		return L"들판";
	const VillageLayout& vl = m_Layout.villages[n];
	const float d = Len(x - vl.center.x, y - vl.center.y) - vl.radius;
	return m_Def.villages[n].name + (d < 30.f ? L" 근처" : L" 쪽 들판");
}

Color WorldScene::RoleColor(NpcRole role) const
{
	switch (role)
	{
	case NpcRole::Farmer: return Color::Rgb(122, 150, 70);
	case NpcRole::Fisher: return Color::Rgb(70, 120, 170);
	case NpcRole::Merchant: return Color::Rgb(170, 120, 60);
	case NpcRole::Carrier: return Color::Rgb(150, 100, 60);
	case NpcRole::Woodcutter: return Color::Rgb(110, 90, 60);
	case NpcRole::Elder: return Color::Rgb(140, 110, 150);
	case NpcRole::Kid: return Color::Rgb(200, 110, 90);
	case NpcRole::Guard: return Color::Rgb(70, 80, 130);
	default: return Color::Rgb(96, 110, 140);
	}
}

std::wstring WorldScene::RoleLabel(NpcRole role) const
{
	switch (role)
	{
	case NpcRole::Farmer: return L"농부";
	case NpcRole::Fisher: return L"어부";
	case NpcRole::Merchant: return L"상인";
	case NpcRole::Carrier: return L"행상";
	case NpcRole::Woodcutter: return L"나무꾼";
	case NpcRole::Elder: return L"노인";
	case NpcRole::Kid: return L"아이";
	case NpcRole::Guard: return L"자경단";
	case NpcRole::Special: return L"이웃";
	default: return L"주민";
	}
}

// ---------------------------------------------------------------------------
// daily routine
// ---------------------------------------------------------------------------
void WorldScene::NpcFace(Actor& a, float x, float y)
{
	const float dx = x - a.x, dy = y - a.y;
	if (std::fabs(dx) + std::fabs(dy) > 1e-3f)
		a.facing = FacingFromScreen((dx - dy) * HW, (dx + dy) * HH);
}

void WorldScene::NpcSay(Npc& n, const std::wstring& text, float time, bool rumor, bool aboutPlayer)
{
	n.bubble = text;
	n.bubbleT = time;
	n.bubbleRumor = rumor;
	n.bubbleAboutPlayer = aboutPlayer;
}

// Walk to a spot; inside a village, cut through the plaza instead of across the houses.
bool WorldScene::NpcGo(Npc& n, const Actor& a, Vec2 goal, bool viaPlaza)
{
	n.path.clear();
	n.pathIdx = 0;
	n.goal = goal;
	n.stuckT = 0.f;
	const int v = VillageAt(a.x, a.y);
	if (viaPlaza && v >= 0)
	{
		const Vec2 c = m_Layout.villages[v].center;
		const Vec2 from = { a.x - c.x, a.y - c.y }, to = { goal.x - c.x, goal.y - c.y };
		const float lf = Len(from.x, from.y), lt = Len(to.x, to.y);
		if (lf > 5.f && lt > 5.f && (from.x * to.x + from.y * to.y) / (lf * lt) < 0.35f)
			n.path.push_back({ c.x + to.x / lt * 3.3f, c.y + to.y / lt * 3.3f });
	}
	n.path.push_back(goal);
	return true;
}

bool WorldScene::NpcFollow(Npc& n, Actor& a, float dt, float speed)
{
	if (n.pathIdx >= (int)n.path.size())
		return true;
	const Vec2 t = n.path[n.pathIdx];
	const float dx = t.x - a.x, dy = t.y - a.y;
	const float d = Len(dx, dy);
	if (d < 0.25f)
	{
		++n.pathIdx;
		return n.pathIdx >= (int)n.path.size();
	}
	const float step = std::min(d, speed * dt);
	bool blocked = false;
	MoveActor(a, dx / d * step, dy / d * step, &blocked);
	a.moving = true;
	a.animT += dt;
	a.facing = FacingFromScreen((dx - dy) * HW, (dx + dy) * HH);
	n.stuckT = blocked ? n.stuckT + dt : std::max(0.f, n.stuckT - dt);
	if (n.stuckT > 1.2f)
	{
		// something is in the way: give up on this waypoint
		n.stuckT = 0.f;
		++n.pathIdx;
		return n.pathIdx >= (int)n.path.size();
	}
	return false;
}

void WorldScene::NpcPickTask(Npc& n, Actor& a)
{
	const int here = n.away ? n.destVillage : n.village;
	const VillageLayout& vl = m_Layout.villages[here];
	const VillageDef& vd = m_Def.villages[here];
	const std::string mood = m_Rumors.MoodKey(n.village);
	n.linger = 5.f + Rand01() * 9.f;

	if (n.stationary)
	{
		if (Dist({ a.x, a.y }, n.post) > 0.7f)
		{
			NpcGo(n, a, n.post, true);
			n.task = NpcTask::Walk;
			n.taskT = 40.f;
		}
		else
		{
			n.task = NpcTask::Idle;
			n.taskT = 4.f + Rand01() * 6.f;
			a.facing = n.postFacing;
		}
		return;
	}

	// carriers: when their stay is over, take a road to another village (or back home)
	if (n.role == NpcRole::Carrier && n.stayT <= 0.f)
	{
		int dest = -1;
		const RoadLayout* road = nullptr;
		std::vector<const RoadLayout*> options;
		for (const RoadLayout& r : m_Layout.roads)
			if (r.a == here || r.b == here)
				options.push_back(&r);
		if (n.away)
		{
			for (const RoadLayout* r : options)
				if ((r->a == here ? r->b : r->a) == n.village)
					road = r;
		}
		if (!road && !options.empty())
			road = options[(size_t)(Rand01() * options.size()) % options.size()];
		if (road)
		{
			dest = road->a == here ? road->b : road->a;
			n.path.clear();
			n.pathIdx = 0;
			if (road->a == here)
				n.path.assign(road->pts.begin(), road->pts.end());
			else
				n.path.assign(road->pts.rbegin(), road->pts.rend());
			const VillageLayout& dl = m_Layout.villages[dest];
			if (!dl.gather.empty())
				n.path.push_back(dl.gather[(size_t)(Rand01() * dl.gather.size()) % dl.gather.size()]);
			n.destVillage = dest;
			n.task = NpcTask::Travel;
			n.taskT = 400.f;
			n.stuckT = 0.f;
			return;
		}
	}

	float wWork = 0.f, wPlaza = 0.25f + vd.gossip * 0.2f, wHome = 0.15f, wWander = 0.2f, wVisit = 0.12f + vd.gossip * 0.25f;
	switch (n.role)
	{
	case NpcRole::Farmer: case NpcRole::Fisher: case NpcRole::Merchant: case NpcRole::Woodcutter: wWork = 0.45f; break;
	case NpcRole::Youth: wWork = 0.2f; break;
	case NpcRole::Elder: wWork = 0.08f; wPlaza += 0.15f; break;
	case NpcRole::Kid: wWander = 0.6f; break;
	case NpcRole::Guard: wWork = 0.f; wPlaza = 0.5f; wWander = 0.5f; wHome = 0.05f; wVisit = 0.05f; break;
	default: break;
	}
	if (mood == "fear")
	{
		wHome *= 4.f;
		wPlaza *= 0.3f;
		wWander *= 0.3f;
	}
	else if (mood == "uneasy")
	{
		wHome *= 2.f;
		wVisit *= 1.5f;   // everyone wants to talk about it
	}
	if (n.away)
		wHome = 0.f;
	const float total = wWork + wPlaza + wHome + wWander + wVisit;
	float r = Rand01() * total;
	Vec2 goal = { a.x, a.y };
	if ((r -= wWork) < 0.f && !vl.work.empty())
	{
		goal = vl.work[(size_t)(Rand01() * vl.work.size()) % vl.work.size()];
		n.linger = 10.f + Rand01() * 14.f;
	}
	else if ((r -= wPlaza) < 0.f && !vl.gather.empty())
	{
		const Vec2 g = vl.gather[(size_t)(Rand01() * vl.gather.size()) % vl.gather.size()];
		goal = { g.x + (Rand01() - 0.5f) * 1.2f, g.y + (Rand01() - 0.5f) * 1.2f };
	}
	else if ((r -= wHome) < 0.f)
		goal = n.home;
	else if ((r -= wWander) < 0.f || vl.gather.empty())
	{
		for (int tries = 0; tries < 8; ++tries)
		{
			const float ang = Rand01() * 2.f * PI, rr = 2.5f + Rand01() * (vl.radius * 0.8f - 2.5f);
			const Vec2 p = { vl.center.x + std::cos(ang) * rr, vl.center.y + std::sin(ang) * rr };
			if (!m_World.Blocked(p.x, p.y, PLAYER_RADIUS))
			{
				goal = p;
				break;
			}
		}
		n.linger = 2.f + Rand01() * 5.f;
	}
	else
	{
		// go and see a neighbour who is standing around: that is where gossip happens
		std::vector<int> cands;
		for (size_t i = 0; i < m_Npcs.size(); ++i)
		{
			const Npc& o = m_Npcs[i];
			const Actor& oa = m_Actors[o.actor];
			if (&o == &n || !Alive(oa) || o.task != NpcTask::Idle || VillageAt(oa.x, oa.y) != here)
				continue;
			cands.push_back((int)i);
		}
		if (!cands.empty())
		{
			const Actor& oa = m_Actors[m_Npcs[cands[(size_t)(Rand01() * cands.size()) % cands.size()]].actor];
			goal = { oa.x + (Rand01() - 0.5f) * 1.4f, oa.y + 1.f };
			n.linger = 3.f;
		}
	}
	NpcGo(n, a, goal, true);
	n.task = NpcTask::Walk;
	n.taskT = 40.f;
}

void WorldScene::UpdateNpc(Actor& a, float dt)
{
	Npc& n = m_Npcs[a.npc];
	n.taskT -= dt;
	n.chatCd -= dt;
	n.assaultCd -= dt;
	n.stayT -= dt;
	if (n.bubbleT > 0.f)
		n.bubbleT -= dt;
	n.fearT = std::max(0.f, n.fearT - dt);
	a.swingCd = std::max(0.f, a.swingCd - dt);
	AdvanceAttack(a, dt);
	a.moving = false;
	const Actor& me = Me();

	// guards: drive off whoever attacked the village
	if (n.role == NpcRole::Guard && a.foe >= 0)
	{
		const Actor& f = m_Actors[a.foe];
		const VillageLayout& home = m_Layout.villages[n.village];
		if (a.foeT > 0.f && Alive(f) && Len(f.x - home.center.x, f.y - home.center.y) < home.radius + GUARD_CHASE)
		{
			n.task = NpcTask::Defend;
			const float dx = f.x - a.x, dy = f.y - a.y, d = Len(dx, dy);
			if (d > ATTACK_RANGE * 0.75f)
			{
				const float step = std::min(d, NPC_RUN * (a.attackT >= 0.f ? 0.35f : 1.f) * dt);
				MoveActor(a, dx / d * step, dy / d * step, nullptr);
				a.moving = true;
				a.animT += dt;
				if (a.attackT < 0.f)
					NpcFace(a, f.x, f.y);
			}
			else if (a.attackT < 0.f && a.swingCd <= 0.f && CanAttack(a, f))
			{
				float sdx, sdy;
				WorldView::WorldDeltaToScreen(dx, dy, sdx, sdy);
				StartAttack(a, sdx, sdy);
				a.swingCd = 0.45f + Rand01() * 0.4f;
			}
			if (n.bubbleT <= 0.f && Rand01() < dt * 0.3f)
				NpcSay(n, L"멈춰라! 마을에서 행패는 용서 못 한다!", 2.5f, false, false);
			return;
		}
		a.foe = -1;
		if (n.task == NpcTask::Defend)
		{
			n.task = NpcTask::Idle;
			n.taskT = 0.5f;
		}
	}

	// running for their life
	if (n.fearT > 0.f && !n.stationary && n.task != NpcTask::Talk)
	{
		n.task = NpcTask::Flee;
		Vec2 goal = n.home;
		if (Dist(goal, { n.fearX, n.fearY }) < 4.f || Dist(goal, { a.x, a.y }) < 0.6f)
		{
			const float dx = a.x - n.fearX, dy = a.y - n.fearY, d = std::max(0.1f, Len(dx, dy));
			goal = { a.x + dx / d * 4.f, a.y + dy / d * 4.f };
		}
		const float dx = goal.x - a.x, dy = goal.y - a.y, d = Len(dx, dy);
		if (d > 0.3f)
		{
			const float step = std::min(d, NPC_RUN * dt);
			MoveActor(a, dx / d * step, dy / d * step, nullptr);
			a.moving = true;
			a.animT += dt;
			NpcFace(a, goal.x, goal.y);
		}
		return;
	}
	if (n.task == NpcTask::Flee)
	{
		n.task = NpcTask::Idle;
		n.taskT = 2.f;
	}

	switch (n.task)
	{
	case NpcTask::Talk:
		NpcFace(a, me.x, me.y);
		return;
	case NpcTask::Chat:
		if (n.chatWith >= 0)
		{
			const Actor& o = m_Actors[m_Npcs[n.chatWith].actor];
			NpcFace(a, o.x, o.y);
		}
		if (n.taskT <= 0.f)
		{
			n.task = NpcTask::Idle;
			n.taskT = 1.f + Rand01() * 3.f;
			n.chatWith = -1;
		}
		return;
	case NpcTask::Walk:
	case NpcTask::Travel:
	{
		const bool done = NpcFollow(n, a, dt, n.task == NpcTask::Travel ? CARRIER_SPEED : NPC_SPEED);
		if (done || n.taskT <= 0.f)
		{
			if (n.task == NpcTask::Travel)
			{
				// arrived: settle in for a while and pass on the news
				n.away = n.destVillage != n.village;
				n.stayT = 40.f + Rand01() * 35.f;
				n.chatCd = 0.f;
			}
			n.task = NpcTask::Idle;
			n.taskT = n.linger;
			if (n.stationary)
				a.facing = n.postFacing;
		}
		return;
	}
	default:
		break;
	}

	// idle: a polite glance at a passer-by, keep away from someone they fear
	const float pdx = me.x - a.x, pdy = me.y - a.y;
	const float pd = Len(pdx, pdy);
	if (pd < 3.5f && Alive(me))
	{
		const int v = n.village;
		const Belief* b = m_Rumors.AboutActor(a.npc, 0);
		const bool wary = b && m_Rumors.Get(b->rumor)->def->valence < 0.f && (m_Rumors.Mood(v).trust < 35.f || b->witnessed);
		if (wary && !n.stationary && pd < 2.6f)
		{
			n.fearT = 1.5f;
			n.fearX = me.x;
			n.fearY = me.y;
			if (n.bubbleT <= 0.f)
				NpcSay(n, L"…가까이 오지 마세요.", 2.f, false, false);
			return;
		}
		NpcFace(a, me.x, me.y);
	}
	else if (n.stationary)
		a.facing = n.postFacing;
	if (n.taskT <= 0.f)
		NpcPickTask(n, a);
}

// ---------------------------------------------------------------------------
// gossip
// ---------------------------------------------------------------------------
void WorldScene::NpcSocial(float dt)
{
	m_SocialT += dt;
	if (m_SocialT < SOCIAL_STEP)
		return;
	m_SocialT = 0.f;
	static float overheardCd = 0.f;
	overheardCd = std::max(0.f, overheardCd - SOCIAL_STEP);
	const Actor& me = Me();

	auto available = [&](const Npc& n) {
		const Actor& a = m_Actors[n.actor];
		return Alive(a) && n.task == NpcTask::Idle && n.chatCd <= 0.f && n.fearT <= 0.f;
	};
	for (size_t i = 0; i < m_Npcs.size(); ++i)
	{
		Npc& ni = m_Npcs[i];
		if (!available(ni))
			continue;
		Actor& ai = m_Actors[ni.actor];
		const int v = VillageAt(ai.x, ai.y);
		if (v < 0)
			continue;
		for (size_t j = i + 1; j < m_Npcs.size(); ++j)
		{
			Npc& nj = m_Npcs[j];
			if (!available(nj))
				continue;
			Actor& aj = m_Actors[nj.actor];
			if (std::fabs(ai.x - aj.x) > CHAT_RANGE || std::fabs(ai.y - aj.y) > CHAT_RANGE || Len(ai.x - aj.x, ai.y - aj.y) > CHAT_RANGE)
				continue;
			const float gossip = m_Def.villages[v].gossip;
			if (Rand01() > 0.35f + gossip * 0.6f)
			{
				ni.chatCd = nj.chatCd = 2.f;
				continue;
			}
			// a chat: each passes on their hottest story the other has not heard
			const float len = 3.5f + Rand01() * 2.5f;
			ni.task = nj.task = NpcTask::Chat;
			ni.taskT = nj.taskT = len;
			ni.chatWith = (int)j;
			nj.chatWith = (int)i;
			ni.chatCd = (10.f + Rand01() * 14.f) / (0.4f + gossip);
			nj.chatCd = (10.f + Rand01() * 14.f) / (0.4f + gossip);
			const int toldJ = m_Rumors.Gossip((int)i, (int)j, m_Time);
			const int toldI = m_Rumors.Gossip((int)j, (int)i, m_Time);
			auto say = [&](int teller, Npc& tn, int told, Npc& other) {
				if (told < 0)
					return false;
				const Rumor* r = m_Rumors.Get(told);
				for (const Belief& b : m_Rumors.Beliefs(teller))
					if (m_Rumors.Get(b.rumor)->root == r->root)
					{
						const bool aboutMe = r->fact.subjectIsPlayer && r->subjectKnown;
						NpcSay(tn, m_Rumors.Line(teller, b), len, true, aboutMe);
						NpcSay(other, NODS[(size_t)(Rand01() * 5) % 5], len * 0.6f, false, false);
						return true;
					}
				return false;
			};
			if (!say((int)i, ni, toldJ, nj) && !say((int)j, nj, toldI, ni))
			{
				const std::vector<std::wstring>& chat = m_Ctx.rumorDB.Chatter(m_Rumors.MoodKey(v));
				if (!chat.empty())
					NpcSay(ni, chat[(size_t)(Rand01() * chat.size()) % chat.size()], len * 0.8f, false, false);
				NpcSay(nj, L"…", len * 0.5f, false, false);
			}
			// the player catches their own name in passing
			const bool aboutMe = (ni.bubbleRumor && ni.bubbleAboutPlayer) || (nj.bubbleRumor && nj.bubbleAboutPlayer);
			if (aboutMe && overheardCd <= 0.f && Len(ai.x - me.x, ai.y - me.y) < OVERHEAR_RANGE)
			{
				m_Toasts.Push(L"누군가 당신 이야기를 수군거립니다…", Color::Rgb(206, 180, 255));
				overheardCd = 20.f;
			}
			break;
		}
	}
}

// ---------------------------------------------------------------------------
// violence, death and newcomers
// ---------------------------------------------------------------------------
void WorldScene::AlertGuards(int village, int attacker, float x, float y)
{
	if (attacker < 0 || IsNpc(m_Actors[attacker]))
		return;
	for (Npc& g : m_Npcs)
	{
		if (g.role != NpcRole::Guard)
			continue;
		Actor& ga = m_Actors[g.actor];
		const VillageLayout& vl = m_Layout.villages[g.village];
		const bool ours = g.village == village || Len(x - vl.center.x, y - vl.center.y) < vl.radius + GUARD_CHASE;
		if (!Alive(ga) || !ours)
			continue;
		ga.foe = attacker;
		ga.foeT = 30.f;
		if (g.bubbleT <= 0.f)
			NpcSay(g, L"거기 서라!", 2.f, false, false);
	}
}

void WorldScene::OnNpcHurt(Actor& victim, int attacker)
{
	Npc& n = m_Npcs[victim.npc];
	const float fx = attacker >= 0 ? m_Actors[attacker].x : victim.x + (Rand01() - 0.5f);
	const float fy = attacker >= 0 ? m_Actors[attacker].y : victim.y + (Rand01() - 0.5f);
	n.lastAttacker = attacker;
	if (n.task == NpcTask::Chat || n.task == NpcTask::Talk)
		n.task = NpcTask::Idle;
	if (n.role != NpcRole::Guard)
	{
		n.fearT = 7.f;
		n.fearX = fx;
		n.fearY = fy;
		NpcSay(n, SCREAMS[(size_t)(Rand01() * 4) % 4], 1.8f, false, false);
	}
	// neighbours scatter
	for (Npc& o : m_Npcs)
	{
		const Actor& oa = m_Actors[o.actor];
		if (&o == &n || !Alive(oa) || o.role == NpcRole::Guard || o.stationary)
			continue;
		if (std::fabs(oa.x - victim.x) < 7.f && std::fabs(oa.y - victim.y) < 7.f)
		{
			o.fearT = std::max(o.fearT, 4.f);
			o.fearX = fx;
			o.fearY = fy;
		}
	}
	if (attacker < 0 || IsNpc(m_Actors[attacker]))
		return;
	AlertGuards(VillageAt(victim.x, victim.y) >= 0 ? VillageAt(victim.x, victim.y) : n.village, attacker, victim.x, victim.y);
	if (Alive(victim) && n.assaultCd <= 0.f && Prog(victim).hp > 0.f)
	{
		n.assaultCd = 30.f;
		const Actor& k = m_Actors[attacker];
		RumorFact f;
		f.type = "assault";
		f.subject = attacker;
		f.subjectName = k.name;
		f.subjectIsPlayer = k.local;
		f.victimName = victim.name;
		ReportFact(f, victim.x, victim.y, Index(victim), false, 9.f);
	}
}

void WorldScene::NpcRespawn(Actor& a, Npc& n)
{
	// a newcomer moves in: new face, new name, knows none of the old stories
	const VillageDef& vd = m_Def.villages[n.village];
	const VillageLayout& vl = m_Layout.villages[n.village];
	++n.generation;
	if (n.role != NpcRole::Guard && n.role != NpcRole::Carrier && !vd.looks.empty())
	{
		n.look = vd.looks[(size_t)(Rand01() * vd.looks.size()) % vd.looks.size()];
		n.female = FemaleLook(n.look);
	}
	a.sprites = SpritesFor(n.look);
	a.name = VillagerName(n.role, n.female);
	SetupNpcStats(a, n.role);
	const Vec2 e = vl.entrances.empty() ? vl.center : vl.entrances[(size_t)(Rand01() * vl.entrances.size()) % vl.entrances.size()];
	a.x = e.x;
	a.y = e.y;
	a.deadT = -1.f;
	a.invuln = 1.f;
	a.hpTrail = 1.f;
	a.foe = -1;
	a.killer = -1;
	n.respawnT = -1.f;
	n.task = NpcTask::Idle;
	n.taskT = 0.f;
	n.fearT = 0.f;
	n.away = false;
	n.askedRumor = -1;
	m_Rumors.ForgetNpc(a.npc);
	m_Rumors.SetNpc(a.npc, n.village, true);
	NpcSay(n, L"안녕하세요! 새로 이사 왔어요.", 3.f, false, false);

	RumorFact f;
	f.type = "newcomer";
	f.victimName = a.name;
	f.village = n.village;
	f.placeName = vd.name;
	ReportFact(f, vl.center.x, vl.center.y, Index(a), false, vl.radius + 6.f);
	JsonWriter ev = m_Ctx.monitor.BeginEvent("npc.newcomer");
	ev.Field("zone", "village." + vd.id).Field("npc", n.id).Field("npc_name", a.name);
	m_Ctx.monitor.Send(ev);
}

// ---------------------------------------------------------------------------
// rumors: from deeds to stories
// ---------------------------------------------------------------------------
void WorldScene::ReportFact(RumorFact fact, float x, float y, int victimActor, bool corpse, float range)
{
	if (fact.village < 0)
		fact.village = VillageAt(x, y);
	if (fact.placeName.empty())
		fact.placeName = PlaceName(x, y);
	const float recognize = std::max(RECOGNIZE_RANGE, range * 0.45f);
	std::vector<std::pair<int, bool>> witnesses;
	for (size_t i = 0; i < m_Npcs.size(); ++i)
	{
		const Npc& n = m_Npcs[i];
		const Actor& a = m_Actors[n.actor];
		if (!Alive(a) || n.actor == victimActor)
			continue;
		const float dx = a.x - x, dy = a.y - y;
		if (std::fabs(dx) > range || std::fabs(dy) > range)
			continue;
		const float d = Len(dx, dy);
		if (d < range)
			witnesses.push_back({ (int)i, d < recognize || fact.subject < 0 });
	}
	// a villager who survives an attack knows exactly who it was
	if (victimActor >= 0 && IsNpc(m_Actors[victimActor]) && Alive(m_Actors[victimActor]))
		witnesses.push_back({ m_Actors[victimActor].npc, true });
	const int id = m_Rumors.Report(fact, witnesses, m_Time);
	if (id < 0)
	{
		if (corpse)
		{
			Corpse c;
			c.fact = fact;
			c.x = x;
			c.y = y;
			m_Corpses.push_back(c);
		}
		return;
	}
	// those who saw violence are shaken
	const RumorDef* def = m_Ctx.rumorDB.Find(fact.type);
	if (def && def->valence < -0.5f)
		for (const auto& w : witnesses)
		{
			Npc& n = m_Npcs[w.first];
			if (n.role == NpcRole::Guard || n.stationary || n.actor == victimActor)
				continue;
			n.fearT = std::max(n.fearT, 5.f);
			n.fearX = x;
			n.fearY = y;
		}
	JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.born");
	e.Field("zone", fact.village >= 0 ? "village." + m_Def.villages[fact.village].id : std::string("world.wilds"))
		.Field("rumor", id).Field("rumor_type", fact.type).Field("subject", fact.subjectName)
		.Field("victim", fact.victimName).Field("place", fact.placeName).Field("witnesses", (int)witnesses.size());
	m_Ctx.monitor.Send(e);
}

void WorldScene::UpdateRumors(float dt)
{
	m_Rumors.Tick(dt, m_Time);

	// bodies nobody saw fall are found by whoever walks past
	for (Corpse& c : m_Corpses)
	{
		c.age += dt;
		if (c.found || c.age > 150.f)
			continue;
		for (size_t i = 0; i < m_Npcs.size(); ++i)
		{
			Npc& n = m_Npcs[i];
			const Actor& a = m_Actors[n.actor];
			if (!Alive(a) || std::fabs(a.x - c.x) > 4.f || std::fabs(a.y - c.y) > 4.f)
				continue;
			const int id = m_Rumors.Report(c.fact, { { (int)i, false } }, m_Time);
			c.found = true;
			NpcSay(n, L"…! 사람이 쓰러져 있어!", 3.f, false, false);
			n.fearT = std::max(n.fearT, 4.f);
			n.fearX = c.x;
			n.fearY = c.y;
			JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.born");
			e.Field("zone", c.fact.village >= 0 ? "village." + m_Def.villages[c.fact.village].id : std::string("world.wilds"))
				.Field("rumor", id).Field("rumor_type", c.fact.type).Field("subject", std::string("unknown"))
				.Field("victim", c.fact.victimName).Field("place", c.fact.placeName).Field("witnesses", 1).Field("found_body", true);
			m_Ctx.monitor.Send(e);
			break;
		}
	}
	m_Corpses.erase(std::remove_if(m_Corpses.begin(), m_Corpses.end(), [](const Corpse& c) { return c.found || c.age > 150.f; }),
		m_Corpses.end());

	m_SuspectT += dt;
	if (m_SuspectT < 1.f)
		return;
	m_SuspectT = 0.f;
	// whoever carries a sword can be blamed for what nobody saw clearly
	std::vector<RumorSuspect> suspects;
	for (const Actor& a : m_Actors)
		if (!IsNpc(a) && Alive(a))
			suspects.push_back({ Index(a), a.name, a.local });
	m_Rumors.SetSuspects(suspects);

	// monitor: the moment a story first reaches a village
	const std::vector<Rumor>& all = m_Rumors.All();
	const int V = (int)m_Layout.villages.size();
	if (m_RumorArrived.size() < all.size())
		m_RumorArrived.resize(all.size(), std::vector<unsigned char>(V, 0));
	for (const Rumor& r : all)
	{
		if (r.root != r.id)
			continue;
		for (int v = 0; v < V; ++v)
		{
			if (m_RumorArrived[r.id][v] || m_Rumors.Awareness(r.id, v) <= 0.f)
				continue;
			m_RumorArrived[r.id][v] = 1;
			JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.arrived");
			e.Field("zone", "village." + m_Def.villages[v].id).Field("rumor", r.id).Field("rumor_type", r.fact.type)
				.Field("subject", r.fact.subjectName).Field("origin", r.origin >= 0 ? m_Def.villages[r.origin].id : std::string("wilds"))
				.Field("delay", (double)(m_Time - r.born));
			m_Ctx.monitor.Send(e);
		}
	}
}

// ---------------------------------------------------------------------------
// talking
// ---------------------------------------------------------------------------
int WorldScene::NearestTalkable() const
{
	const Actor& me = Me();
	int best = -1;
	float bestD = TALK_RANGE;
	for (const Npc& n : m_Npcs)
	{
		const Actor& a = m_Actors[n.actor];
		if (!Alive(a) || n.task == NpcTask::Flee || n.task == NpcTask::Defend || n.fearT > 0.f)
			continue;
		const float dx = a.x - me.x, dy = a.y - me.y;
		if (std::fabs(dx) > TALK_RANGE || std::fabs(dy) > TALK_RANGE)
			continue;
		const float d = Len(dx, dy);
		if (d < bestD)
		{
			bestD = d;
			best = n.actor;
		}
	}
	return best;
}

void WorldScene::TalkTo(int actor)
{
	Actor& a = m_Actors[actor];
	Npc& n = m_Npcs[a.npc];
	Actor& me = Me();
	NpcFace(a, me.x, me.y);
	NpcFace(me, a.x, a.y);
	me.moving = false;
	a.moving = false;
	if (n.task == NpcTask::Chat && n.chatWith >= 0)
	{
		Npc& o = m_Npcs[n.chatWith];
		o.task = NpcTask::Idle;
		o.chatWith = -1;
	}
	n.task = NpcTask::Talk;
	n.chatWith = -1;
	n.bubbleT = -1.f;
	m_TalkNpc = a.npc;
	const int v = n.village;
	const Belief* aboutMe = m_Rumors.AboutActor(a.npc, 0);
	std::string node;

	if (n.special)
	{
		if (n.id == "elder")
			node = !n.greeted ? "elder_greet" : "elder_again";
		else if (n.id == "sohee" || n.id == "deokbae" || n.id == "sunja")
			node = !n.greeted ? n.id + "_greet" : n.id + "_again_" + (n.tone.empty() ? std::string("polite") : n.tone);
		else
			node = n.id + "_bark" + std::to_string(1 + (n.barkIndex++ % 3));
		// a neighbour who heard something about you brings it up first
		const Rumor* r = aboutMe ? m_Rumors.Get(aboutMe->rumor) : nullptr;
		if (r && n.greeted && r->root != n.askedRumor && r->heat > 0.1f)
		{
			n.askedRumor = r->root;
			const bool bad = r->def->valence < 0.f;
			const std::wstring line = (bad ? L"저… 이상한 얘기를 들었어요. " : L"얘기 들었어요! ") + m_Rumors.Line(a.npc, *aboutMe);
			m_Dialogue.StartLine(n.id, L"", Color(), bad ? "worried" : "happy", line, node);
		}
		else
			m_Dialogue.Start(node);
	}
	else
	{
		std::wstring text;
		const Rumor* r = aboutMe ? m_Rumors.Get(aboutMe->rumor) : nullptr;
		if (r && r->def->valence < 0.f && (m_Rumors.Mood(v).trust < 35.f || aboutMe->witnessed))
		{
			const std::vector<std::wstring>& cold = m_Ctx.rumorDB.Chatter("distrust");
			text = cold.empty() ? std::wstring(L"…") : cold[(size_t)(Rand01() * cold.size()) % cold.size()];
		}
		else if (const Belief* h = m_Rumors.Hottest(a.npc))
			text = m_Rumors.Line(a.npc, *h);
		else
		{
			const std::vector<std::wstring>& chat = m_Ctx.rumorDB.Chatter(m_Rumors.MoodKey(v));
			text = chat.empty() ? std::wstring(L"안녕하세요.") : chat[(size_t)(Rand01() * chat.size()) % chat.size()];
		}
		m_Dialogue.StartLine("", a.name, RoleColor(n.role), "normal", text);
		node = "_line";
	}

	JsonWriter e = m_Ctx.monitor.BeginEvent("npc.talk");
	e.Field("zone", "village." + m_Def.villages[v].id).Field("npc", n.id).Field("npc_name", a.name).Field("node", node);
	m_Ctx.monitor.Send(e);
}

void WorldScene::OnDialogueShow(const DialogueNode& node)
{
	int speaker = -1;
	for (size_t i = 0; i < m_Npcs.size(); ++i)
		if (m_Npcs[i].special && m_Npcs[i].id == node.speaker)
			speaker = (int)i;
	if (speaker < 0)
		return;
	Npc& n = m_Npcs[speaker];
	if (!node.memory.empty() && std::find(n.memories.begin(), n.memories.end(), node.memory) == n.memories.end())
	{
		n.memories.push_back(node.memory);
		const SpeakerInfo* sp = FindSpeaker(n.id);
		m_Toasts.Push(std::wstring(sp ? sp->shortName : L"") + L"의 기억에 남았습니다 : 「" + node.memory + L"」",
			Color::Rgb(120, 170, 236));
	}
	for (const std::string& action : node.actions)
		if (action == "greet")
			n.greeted = true;
}

void WorldScene::OnDialogueChoose(const DialogueChoice& c)
{
	if (m_TalkNpc < 0)
		return;
	Npc& n = m_Npcs[m_TalkNpc];
	n.affinity += c.affinity;
	if (n.tone.empty())
		n.tone = c.tone;
	const std::wstring amount = (c.affinity >= 0 ? L"+" : L"") + std::to_wstring(c.affinity);
	m_Toasts.Push(m_Actors[n.actor].name + L"  호감도 " + amount,
		c.affinity >= 0 ? Color::Rgb(236, 110, 140) : Color::Rgb(130, 130, 146), m_Ctx.atlas.Find("heart"));
	JsonWriter e = m_Ctx.monitor.BeginEvent("npc.affinity");
	e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("delta", c.affinity)
		.Field("affinity", n.affinity).Field("tone", n.tone);
	m_Ctx.monitor.Send(e);
}

// ---------------------------------------------------------------------------
// arriving in villages
// ---------------------------------------------------------------------------
void WorldScene::UpdateVillageVisit(float dt)
{
	(void)dt;
	const int v = VillageAt(Me().x, Me().y);
	if (v == m_CurrentVillage)
		return;
	m_CurrentVillage = v;
	if (v < 0)
		return;
	m_BannerVillage = v;
	m_BannerT = 0.f;
	if (!m_Visited[v])
	{
		m_Visited[v] = 1;
		int count = 0;
		for (unsigned char b : m_Visited)
			count += b;
		if (count > 1)
			m_Toasts.Push(m_Def.villages[v].name + L"에 처음 와 봤습니다  (" + std::to_wstring(count) + L"/" +
				std::to_wstring(m_Visited.size()) + L")", GOLD);
		JsonWriter e = m_Ctx.monitor.BeginEvent("village.visited");
		e.Field("zone", "village." + m_Def.villages[v].id).Field("visited", count);
		m_Ctx.monitor.Send(e);
	}
}

// ---------------------------------------------------------------------------
// monitoring
// ---------------------------------------------------------------------------
void WorldScene::ReportZones(JsonWriter& w) const
{
	static const char* const TASKS[] = { "idle", "walking", "chatting", "talking", "fleeing", "defending", "traveling" };
	static const char* const ROLES[] = { "farmer", "fisher", "merchant", "woodcutter", "elder", "kid", "guard", "youth", "carrier", "special" };
	static const char* const STATE_NAMES[] = {
		"idle", "wander", "chase", "windup", "attack", "recover", "stunned", "return", "dying", "dead" };
	const Actor& me = Me();
	const int V = (int)m_Layout.villages.size();
	const std::vector<Rumor>& rumors = m_Rumors.All();

	// ---- villages: people, mood, what they believe
	for (int v = 0; v < V; ++v)
	{
		const VillageDef& vd = m_Def.villages[v];
		const VillageLayout& vl = m_Layout.villages[v];
		const VillageMood& mood = m_Rumors.Mood(v);
		int total = 0, alive = 0, specials = 0, chatting = 0, talking = 0, walking = 0, fleeing = 0, away = 0, guards = 0;
		for (const Npc& n : m_Npcs)
		{
			if (n.village != v)
				continue;
			const Actor& a = m_Actors[n.actor];
			++total;
			if (!Alive(a))
				continue;
			++alive;
			specials += n.special;
			chatting += n.task == NpcTask::Chat;
			talking += n.task == NpcTask::Talk;
			walking += a.moving;
			fleeing += n.fearT > 0.f;
			away += n.away;
			guards += n.role == NpcRole::Guard;
		}
		int known = 0;
		for (const Rumor& r : rumors)
			if (r.root == r.id && m_Rumors.Awareness(r.id, v) > 0.f)
				++known;

		w.BeginObject();
		w.Field("id", "village." + vd.id).Field("name", vd.name).Field("kind", "village").Field("active", true)
			.Field("theme", vd.theme);
		w.Key("summary").BeginObject()
			.Field("npcs", alive)
			.Field("residents", total)
			.Field("dead", total - alive)
			.Field("specials", specials)
			.Field("guards", guards)
			.Field("talking", talking)
			.Field("chatting", chatting)
			.Field("walking", walking)
			.Field("fleeing", fleeing)
			.Field("carriers_away", away)
			.Field("mobs", 0)
			.Field("visited", m_Visited[v] != 0)
			.Field("player_inside", m_CurrentVillage == v)
			.Field("mood", m_Rumors.MoodLabel(v))
			.Field("mood_key", m_Rumors.MoodKey(v))
			.Field("safety", (double)mood.safety)
			.Field("cheer", (double)mood.cheer)
			.Field("trust", (double)mood.trust)
			.Field("buzz", (double)mood.buzz)
			.Field("rumors_known", known)
			.Field("gossip", (double)vd.gossip)
			.Field("distort", (double)vd.distort)
			.EndObject();
		w.Key("bounds").BeginObject().Field("x", (double)vl.center.x).Field("y", (double)vl.center.y)
			.Field("r", (double)vl.radius).EndObject();
		w.Key("player").BeginObject().Field("x", (double)me.x).Field("y", (double)me.y).EndObject();

		w.Key("npcs").BeginArray();
		for (const Npc& n : m_Npcs)
		{
			if (n.village != v)
				continue;
			const Actor& a = m_Actors[n.actor];
			const Belief* hot = Alive(a) ? m_Rumors.Hottest(a.npc) : nullptr;
			w.BeginObject()
				.Field("id", n.id)
				.Field("name", a.name)
				.Field("role", ROLES[(int)n.role])
				.Field("special", n.special)
				.Field("state", !Alive(a) ? "dead" : (n.fearT > 0.f ? "fleeing" : TASKS[(int)n.task]))
				.Field("x", (double)a.x)
				.Field("y", (double)a.y)
				.Field("away", n.away)
				.Field("hp", (double)a.prog.hp)
				.Field("knows", (int)m_Rumors.Beliefs(a.npc).size())
				.Field("player_dist", (double)Len(a.x - me.x, a.y - me.y))
				.Field("affinity", n.affinity)
				.Field("greeted", n.greeted)
				.Field("talks_about", hot ? m_Rumors.Line(a.npc, *hot) : std::wstring());
			w.Key("memories").BeginArray();
			for (const std::wstring& m : n.memories)
				w.Value(m);
			w.EndArray();
			w.EndObject();
		}
		w.EndArray();

		w.Key("rumors").BeginArray();
		for (const Rumor& r : rumors)
		{
			if (r.root != r.id)
				continue;
			const float aw = m_Rumors.Awareness(r.id, v);
			if (aw <= 0.f)
				continue;
			w.BeginObject()
				.Field("id", r.id)
				.Field("type", r.fact.type)
				.Field("subject", r.fact.subjectName)
				.Field("about_player", r.fact.subjectIsPlayer)
				.Field("valence", (double)r.def->valence)
				.Field("heat", (double)r.heat)
				.Field("awareness", (double)aw)
				.Field("belief", (double)m_Rumors.AvgBelief(r.id, v))
				.EndObject();
		}
		w.EndArray();
		w.EndObject();
	}

	// ---- the wilds: monsters, adventurers, the player
	{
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
				elitesAlive += m.def->elite;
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
		int visited = 0;
		for (unsigned char b : m_Visited)
			visited += b;

		w.BeginObject();
		w.Field("id", "world.wilds").Field("name", L"들판").Field("kind", "field").Field("active", true)
			.Field("seed", m_Layout.seed);
		w.Key("summary").BeginObject()
			.Field("npcs", 0)
			.Field("mobs", (int)m_Monsters.size())
			.Field("mobs_alive", alive)
			.Field("mobs_dead", (int)m_Monsters.size() - alive)
			.Field("mobs_engaged", engaged)
			.Field("elites_alive", elitesAlive)
			.Field("kills", kills)
			.Field("villagers_killed", m_NpcKills)
			.Field("chests", (int)m_Chests.size())
			.Field("chests_opened", m_ChestsOpened)
			.Field("drops_on_ground", (int)m_Drops.size())
			.Field("play_time", (double)m_PlayTime)
			.Field("villages_visited", visited)
			.Field("goal_level", m_GoalLevel)
			.Field("cleared", m_Cleared)
			.EndObject();
		w.Key("player").BeginObject()
			.Field("x", (double)me.x)
			.Field("y", (double)me.y)
			.Field("dead", !Alive(me))
			.Field("karma", m_P.karma)
			.Field("pk_mode", me.pkMode)
			.Field("safe_zone", me.inSafe)
			.Field("village", m_CurrentVillage >= 0 ? m_Def.villages[m_CurrentVillage].id : std::string("wilds"))
			.EndObject();

		static const char* const MIND_NAMES[] = { "hunt", "engage", "retreat", "wander" };
		static const char* const STYLE_NAMES[] = { "peaceful", "pker", "guard" };
		w.Key("adventurers").BeginArray();
		for (const Actor& a : m_Actors)
		{
			if (a.kind != ActorKind::Bot)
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

	// ---- the rumor mill: every story, how far it got, how it changed
	{
		int roots = 0, versions = 0;
		for (const Rumor& r : rumors)
		{
			roots += r.root == r.id;
			versions += r.root != r.id;
		}
		w.BeginObject();
		w.Field("id", "world.rumors").Field("name", L"소문").Field("kind", "rumors").Field("active", true);
		w.Key("summary").BeginObject()
			.Field("npcs", 0)
			.Field("mobs", 0)
			.Field("rumors", roots)
			.Field("versions", versions)
			.Field("retellings", m_Rumors.Retellings())
			.Field("distortions", m_Rumors.Distortions())
			.Field("unfound_bodies", (int)m_Corpses.size())
			.EndObject();
		w.Key("villages").BeginArray();
		for (int v = 0; v < V; ++v)
			w.Value(m_Def.villages[v].name);
		w.EndArray();
		w.Key("rumors").BeginArray();
		std::vector<const Rumor*> list;
		for (const Rumor& r : rumors)
			if (r.root == r.id)
				list.push_back(&r);
		std::sort(list.begin(), list.end(), [](const Rumor* a, const Rumor* b) { return a->heat > b->heat; });
		if (list.size() > 30)
			list.resize(30);
		for (const Rumor* r : list)
		{
			int nver = 0;
			bool blamed = false;
			int maxExag = 0;
			for (const Rumor& x : rumors)
				if (x.root == r->id && x.id != r->id)
				{
					++nver;
					blamed = blamed || x.misattributed;
					maxExag = std::max(maxExag, x.exaggeration);
				}
			w.BeginObject()
				.Field("id", r->id)
				.Field("type", r->fact.type)
				.Field("subject", r->fact.subjectName)
				.Field("about_player", r->fact.subjectIsPlayer)
				.Field("victim", r->fact.victimName)
				.Field("place", r->fact.placeName)
				.Field("origin", r->origin >= 0 ? m_Def.villages[r->origin].name : std::wstring(L"들판"))
				.Field("valence", (double)r->def->valence)
				.Field("heat", (double)r->heat)
				.Field("count", r->fact.count)
				.Field("age", (double)(m_Time - r->born))
				.Field("versions", nver)
				.Field("misattributed", blamed)
				.Field("max_exaggeration", maxExag);
			w.Key("awareness").BeginArray();
			for (int v = 0; v < V; ++v)
				w.Value((double)m_Rumors.Awareness(r->id, v));
			w.EndArray();
			w.EndObject();
		}
		w.EndArray();
		w.EndObject();
	}
}
