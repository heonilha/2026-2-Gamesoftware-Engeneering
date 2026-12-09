#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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
	// Villagers move every frame (60 Hz) but decide - wake up, pick the next task, react to the
	// player passing by - on a 10 Hz tick. Each villager's tick is offset by its index so the
	// decisions (some run A*) are spread over the frames instead of landing on the same one.
	const float NPC_THINK = 0.1f;
	const int NPC_THINK_SLOTS = 6;        // 60 Hz / 10 Hz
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
	const wchar_t* const SET_OUT_LINES[] = { L"괴물 좀 잡고 올게요!", L"오늘은 저쪽 들판이다.", L"같이 가자, 사냥이다!", L"마을 근처는 우리가 지킨다." };
	const wchar_t* const NODS[] = { L"그러게 말이에요.", L"정말요?", L"어머나…", L"에이, 설마.", L"그렇구먼." };

	const char* const FEMALE_LOOKS[] = { "farmer_b", "fisher_c", "merchant_b", "elder_a", "elder_c", "kid_b", "young_a", "young_c", "malsun" };

	bool FemaleLook(const std::string& look)
	{
		for (const char* f : FEMALE_LOOKS)
			if (look == f)
				return true;
		return false;
	}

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
	else if (role == NpcRole::Youth || role == NpcRole::Woodcutter)
	{
		// the ones who go out hunting (WorldHunt.cpp): weaker than a fresh adventurer, but they grow
		a.prog.level = 1;
		a.prog.attr[ATTR_STR] = 4;
		a.prog.attr[ATTR_DEX] = 3;
		a.prog.attr[ATTR_VIT] = 3;
		a.prog.attr[ATTR_LUK] = 2;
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
	n.thinkT = NPC_THINK * (float)(m_Npcs.size() % NPC_THINK_SLOTS) / NPC_THINK_SLOTS;
	AssignSleepHours(n);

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
		(void)vl;
		// named neighbours first (world.txt "special:"), ordinary residents fill the rest
		int slots = m_Def.residents - SpawnSpecials(v);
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

// Walk to a spot; plan an A* route over the collision-verified tile grid and smooth it.
bool WorldScene::LineWalkable(Vec2 a, Vec2 b) const
{
	const float dx = b.x - a.x, dy = b.y - a.y;
	const float dist = Len(dx, dy);
	if (dist < 1e-4f)
		return !m_World.Blocked(b.x, b.y, PLAYER_RADIUS);
	const int steps = std::max(1, (int)std::ceil(dist / 0.25f));
	for (int i = 1; i <= steps; ++i)
	{
		const float t = (float)i / steps;
		if (m_World.Blocked(a.x + dx * t, a.y + dy * t, PLAYER_RADIUS))
			return false;
	}
	return true;
}

bool WorldScene::FindPath(Vec2 start, Vec2 goal, std::vector<Vec2>& outPath)
{
	outPath.clear();
	const int S = m_World.Size();
	auto clampTile = [S](float v) { return std::max(0, std::min(S - 1, (int)std::floor(v))); };
	auto nearestWalkable = [&](float wx, float wy, int tx, int ty, bool checkLine) -> int {
		if (m_World.NavWalkable(tx, ty) && (!checkLine || LineWalkable({ wx, wy }, { tx + 0.5f, ty + 0.5f })))
			return ty * S + tx;
		int best = -1;
		float bestD = 1e9f;
		for (int r = 1; r <= 3 && best < 0; ++r)
		{
			for (int oy = -r; oy <= r; ++oy)
			{
				for (int ox = -r; ox <= r; ++ox)
				{
					const int nx = tx + ox, ny = ty + oy;
					if (!m_World.NavWalkable(nx, ny))
						continue;
					const Vec2 c = { nx + 0.5f, ny + 0.5f };
					if (checkLine && !LineWalkable({ wx, wy }, c))
						continue;
					const float d = (c.x - wx) * (c.x - wx) + (c.y - wy) * (c.y - wy);
					if (d < bestD)
					{
						bestD = d;
						best = ny * S + nx;
					}
				}
			}
		}
		if (best < 0 && checkLine)
		{
			for (int r = 0; r <= 3 && best < 0; ++r)
			{
				for (int oy = -r; oy <= r; ++oy)
				{
					for (int ox = -r; ox <= r; ++ox)
					{
						const int nx = tx + ox, ny = ty + oy;
						if (!m_World.NavWalkable(nx, ny))
							continue;
						const float cx = nx + 0.5f - wx, cy = ny + 0.5f - wy;
						const float d = cx * cx + cy * cy;
						if (d < bestD)
						{
							bestD = d;
							best = ny * S + nx;
						}
					}
				}
			}
		}
		return best;
	};

	const bool goalExact = !m_World.Blocked(goal.x, goal.y, PLAYER_RADIUS);
	const int st = nearestWalkable(start.x, start.y, clampTile(start.x), clampTile(start.y), true);
	const int gt = nearestWalkable(goal.x, goal.y, clampTile(goal.x), clampTile(goal.y), goalExact);
	if (st < 0 || gt < 0)
	{
		outPath.push_back(goal);
		return false;
	}
	const Vec2 finalGoal = goalExact ? goal : Vec2{ gt % S + 0.5f, gt / S + 0.5f };
	if (Dist(start, finalGoal) < 20.f && LineWalkable(start, finalGoal))
	{
		outPath.push_back(finalGoal);
		return true;
	}
	if (st == gt)
	{
		const Vec2 mid = { gt % S + 0.5f, gt / S + 0.5f };
		if (Dist(start, mid) > 0.1f && !LineWalkable(start, finalGoal))
			outPath.push_back(mid);
		outPath.push_back(finalGoal);
		return true;
	}

	const size_t total = (size_t)S * S;
	if (m_Nav.seenGen.size() != total || m_Nav.gen == 0xffffffffu)
	{
		m_Nav.seenGen.assign(total, 0);
		m_Nav.closedGen.assign(total, 0);
		m_Nav.gScore.assign(total, 0.f);
		m_Nav.parent.assign(total, -1);
		m_Nav.gen = 1;
	}
	else
		++m_Nav.gen;
	const uint32_t gen = m_Nav.gen;
	const int gx = gt % S, gy = gt / S;
	auto heuristic = [gx, gy](int x, int y) -> float {
		const float adx = (float)std::abs(x - gx), ady = (float)std::abs(y - gy);
		return (std::max(adx, ady) + 0.41421356f * std::min(adx, ady)) * 1.001f;
	};

	struct NavNode { float f; int tile; };
	auto cmp = [](const NavNode& a, const NavNode& b) { return a.f > b.f; };
	std::vector<NavNode> open;
	open.reserve(256);

	m_Nav.seenGen[st] = gen;
	m_Nav.gScore[st] = 0.f;
	m_Nav.parent[st] = -1;
	float bestH = heuristic(st % S, st / S);
	int bestNode = st;
	open.push_back({ bestH, st });

	static const int NB[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
	static const float COST[8] = { 1.f, 1.f, 1.f, 1.f, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f };
	bool reached = false;
	int expanded = 0;
	while (!open.empty() && expanded < 16000)
	{
		std::pop_heap(open.begin(), open.end(), cmp);
		const int cur = open.back().tile;
		open.pop_back();
		if (m_Nav.closedGen[cur] == gen)
			continue;
		m_Nav.closedGen[cur] = gen;
		if (cur == gt)
		{
			reached = true;
			break;
		}
		++expanded;
		const int cx = cur % S, cy = cur / S;
		const float curG = m_Nav.gScore[cur];
		for (int k = 0; k < 8; ++k)
		{
			if (!m_World.NavCanStep(cx, cy, NB[k][0], NB[k][1]))
				continue;
			const int nx = cx + NB[k][0], ny = cy + NB[k][1];
			const int nt = ny * S + nx;
			if (m_Nav.closedGen[nt] == gen)
				continue;
			const float ng = curG + COST[k];
			if (m_Nav.seenGen[nt] != gen || ng < m_Nav.gScore[nt])
			{
				m_Nav.seenGen[nt] = gen;
				m_Nav.gScore[nt] = ng;
				m_Nav.parent[nt] = cur;
				const float h = heuristic(nx, ny);
				if (h < bestH)
				{
					bestH = h;
					bestNode = nt;
				}
				open.push_back({ ng + h, nt });
				std::push_heap(open.begin(), open.end(), cmp);
			}
		}
	}

	const int endNode = reached ? gt : bestNode;
	if (endNode == st)
	{
		outPath.push_back(finalGoal);
		return reached;
	}
	std::vector<Vec2> raw;
	for (int t = endNode; t >= 0 && t != st; t = m_Nav.parent[t])
		raw.push_back({ t % S + 0.5f, t / S + 0.5f });
	std::reverse(raw.begin(), raw.end());
	if (reached && goalExact && (raw.empty() || Dist(raw.back(), finalGoal) > 0.05f))
		raw.push_back(finalGoal);

	// Greedy string-pulling within a bounded lookahead so waypoints stay minimal and O(N).
	Vec2 cur = start;
	size_t idx = 0;
	while (idx < raw.size())
	{
		size_t farthest = idx;
		const size_t limit = std::min(raw.size() - 1, idx + 28);
		for (size_t j = limit; j > idx; --j)
		{
			if (LineWalkable(cur, raw[j]))
			{
				farthest = j;
				break;
			}
		}
		outPath.push_back(raw[farthest]);
		cur = raw[farthest];
		idx = farthest + 1;
	}
	return reached;
}

bool WorldScene::NpcGo(Npc& n, const Actor& a, Vec2 goal, bool viaPlaza)
{
	(void)viaPlaza;
	n.pathIdx = 0;
	n.goal = goal;
	n.stuckT = 0.f;
	n.repathed = false;
	return FindPath({ a.x, a.y }, goal, n.path);
}

bool WorldScene::NpcFollow(Npc& n, Actor& a, float dt, float speed)
{
	while (n.pathIdx < (int)n.path.size())
	{
		const Vec2 t = n.path[n.pathIdx];
		const float dx = t.x - a.x, dy = t.y - a.y;
		const float d = Len(dx, dy);
		if (d >= 0.25f)
		{
			const float step = std::min(d, speed * dt);
			bool blocked = false;
			MoveActor(a, dx / d * step, dy / d * step, &blocked);
			a.moving = true;
			a.animT += dt;
			a.facing = FacingFromScreen((dx - dy) * HW, (dx + dy) * HH);
			n.stuckT = blocked ? n.stuckT + dt : std::max(0.f, n.stuckT - dt);
			if (n.stuckT > 0.9f)
			{
				n.stuckT = 0.f;
				if (!n.repathed && n.task == NpcTask::Walk)
				{
					n.repathed = true;
					FindPath({ a.x, a.y }, n.goal, n.path);
					n.pathIdx = 0;
					return n.path.empty();
				}
				++n.pathIdx;
				return n.pathIdx >= (int)n.path.size();
			}
			return false;
		}
		++n.pathIdx;
	}
	return true;
}

void WorldScene::NpcPickTask(Npc& n, Actor& a)
{
	const int here = n.away ? n.destVillage : n.village;
	const VillageLayout& vl = m_Layout.villages[here];
	const VillageDef& vd = m_Def.villages[here];
	const std::string mood = m_Rumors.MoodKey(n.village);
	n.linger = 5.f + Rand01() * 9.f;

	// bedtime: walk home, then go inside until morning
	if (ShouldSleep(n))
	{
		if (Dist({ a.x, a.y }, n.home) > 0.9f)
		{
			NpcGo(n, a, n.home, true);
			n.task = NpcTask::Walk;
			n.taskT = 60.f;
			n.linger = 0.2f;
		}
		else
		{
			n.task = NpcTask::Sleep;
			n.indoors = true;
			n.bubbleT = -1.f;
			n.chatWith = -1;
			a.moving = false;
		}
		return;
	}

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
		if (road && !road->pts.empty())
		{
			dest = road->a == here ? road->b : road->a;
			const VillageLayout& sl = m_Layout.villages[here];
			const VillageLayout& dl = m_Layout.villages[dest];
			std::vector<Vec2> roadPts;
			if (road->a == here)
				roadPts.assign(road->pts.begin(), road->pts.end());
			else
				roadPts.assign(road->pts.rbegin(), road->pts.rend());
			// Skip road endpoints overlapping the plaza well.
			size_t r0 = 0;
			while (r0 + 1 < roadPts.size() && (Dist(roadPts[r0], sl.center) < 2.2f || m_World.Blocked(roadPts[r0].x, roadPts[r0].y, PLAYER_RADIUS)))
				++r0;
			size_t r1 = roadPts.size();
			while (r1 > r0 + 1 && (Dist(roadPts[r1 - 1], dl.center) < 2.2f || m_World.Blocked(roadPts[r1 - 1].x, roadPts[r1 - 1].y, PLAYER_RADIUS)))
				--r1;

			n.path.clear();
			n.pathIdx = 0;
			FindPath({ a.x, a.y }, roadPts[r0], n.path);
			for (size_t k = r0 + 1; k < r1; ++k)
				n.path.push_back(roadPts[k]);
			Vec2 destSpot = { dl.center.x + 2.f, dl.center.y + 2.f };
			if (!dl.gather.empty())
				destSpot = dl.gather[(size_t)(Rand01() * dl.gather.size()) % dl.gather.size()];
			std::vector<Vec2> tail;
			FindPath(roadPts[r1 - 1], destSpot, tail);
			n.path.insert(n.path.end(), tail.begin(), tail.end());
			n.goal = destSpot;
			n.destVillage = dest;
			n.task = NpcTask::Travel;
			n.taskT = 400.f;
			n.stuckT = 0.f;
			n.repathed = false;
			return;
		}
	}

	// hunters: by day, now and then, out to the fields around the village (WorldHunt.cpp).
	// A village living in fear sends them out more often.
	if (WantsHunt(n, a) && Rand01() < (mood == "fear" || mood == "uneasy" ? 0.6f : 0.35f))
	{
		const float budget = 70.f + Rand01() * 70.f;
		if (StartHunt(n, a, budget, -1))
		{
			NpcSay(n, SET_OUT_LINES[(size_t)(Rand01() * 4) % 4], 2.5f, false, false);
			RecruitHunters(n, budget, a.monTarget);
			return;
		}
		n.huntCd = 20.f;   // nothing worth hunting nearby: look again later
	}

	// what people of this trade do at this hour (schedule.txt); chatty villages visit more
	const RoutineDef& rt = m_Def.Routine(RoleKey(n.role));
	const float* w = rt.weights[Phase()];
	float wWork = w[ACT_WORK], wPlaza = w[ACT_PLAZA] * (0.8f + vd.gossip * 0.4f), wHome = w[ACT_HOME];
	float wWander = w[ACT_WANDER], wVisit = w[ACT_VISIT] * (0.6f + vd.gossip * 0.8f);
	if (wWork + wPlaza + wHome + wWander + wVisit <= 0.f)
		wWander = 1.f;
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
	const float total = std::max(0.001f, wWork + wPlaza + wHome + wWander + wVisit);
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
			if (m_World.Blocked(goal.x, goal.y, PLAYER_RADIUS))
				goal = { oa.x, oa.y };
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
	n.repathCd = std::max(0.f, n.repathCd - dt);
	if (n.bubbleT > 0.f)
		n.bubbleT -= dt;
	n.fearT = std::max(0.f, n.fearT - dt);
	n.huntCd = std::max(0.f, n.huntCd - dt);
	a.swingCd = std::max(0.f, a.swingCd - dt);
	AdvanceAttack(a, dt);
	a.moving = false;
	const Actor& me = Me();
	// decision tick (10 Hz); everything that moves the villager still runs every frame
	n.thinkT -= dt;
	const bool think = n.thinkT <= 0.f;
	if (think)
		n.thinkT = n.thinkT < -NPC_THINK ? NPC_THINK : n.thinkT + NPC_THINK;

	if (n.task == NpcTask::Sleep)
	{
		if (!think || ShouldSleep(n))
			return;
		// morning: out of the house and into the day
		n.indoors = false;
		n.task = NpcTask::Idle;
		n.taskT = 0.5f + Rand01() * 2.f;
		a.x = n.home.x;
		a.y = n.home.y;
		a.facing = Facing::Down;
		if (Rand01() < 0.3f)
			NpcSay(n, Rand01() < 0.5f ? L"하암~ 잘 잤다." : L"오늘도 힘내 볼까!", 2.5f, false, false);
		return;
	}

	// guards: drive off whoever attacked the village
	if (n.role == NpcRole::Guard && a.foe >= 0)
	{
		const Actor& f = m_Actors[a.foe];
		const VillageLayout& home = m_Layout.villages[n.village];
		if (a.foeT > 0.f && Alive(f) && Len(f.x - home.center.x, f.y - home.center.y) < home.radius + GUARD_CHASE)
		{
			if (n.task != NpcTask::Defend)
			{
				n.task = NpcTask::Defend;
				n.path.clear();
				n.pathIdx = 0;
				n.stuckT = 0.f;
			}
			const float dx = f.x - a.x, dy = f.y - a.y, d = Len(dx, dy);
			if (d > ATTACK_RANGE * 0.75f)
			{
				const float runSpeed = NPC_RUN * (a.attackT >= 0.f ? 0.35f : 1.f);
				if (n.repathCd <= 0.f && LineWalkable({ a.x, a.y }, { f.x, f.y }))
				{
					n.path.clear();
					n.pathIdx = 0;
				}
				if (n.pathIdx < (int)n.path.size())
				{
					NpcFollow(n, a, dt, runSpeed);
					if (n.repathCd <= 0.f)
					{
						FindPath({ a.x, a.y }, { f.x, f.y }, n.path);
						n.pathIdx = 0;
						n.repathCd = 0.55f;
					}
				}
				else
				{
					const float step = std::min(d, runSpeed * dt);
					bool blocked = false;
					MoveActor(a, dx / d * step, dy / d * step, &blocked);
					a.moving = true;
					a.animT += dt;
					if (a.attackT < 0.f)
						NpcFace(a, f.x, f.y);
					n.stuckT = blocked ? n.stuckT + dt : std::max(0.f, n.stuckT - dt);
					if (n.stuckT > 0.25f && n.repathCd <= 0.f)
					{
						n.stuckT = 0.f;
						FindPath({ a.x, a.y }, { f.x, f.y }, n.path);
						n.pathIdx = 0;
						n.repathCd = 0.55f;
					}
				}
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
			n.path.clear();
			n.pathIdx = 0;
		}
	}

	// running for their life
	if (n.fearT > 0.f && !n.stationary && n.task != NpcTask::Talk && n.task != NpcTask::Hunt)
	{
		const bool entered = n.task != NpcTask::Flee;
		n.task = NpcTask::Flee;
		const float fearDist = Dist({ a.x, a.y }, { n.fearX, n.fearY });
		if (entered || (n.pathIdx >= (int)n.path.size() && fearDist < 5.f) || (n.stuckT > 0.4f && n.repathCd <= 0.f))
		{
			Vec2 goal = n.home;
			if (Dist(goal, { n.fearX, n.fearY }) < 4.f || Dist(goal, { a.x, a.y }) < 1.f)
			{
				const float baseAng = std::atan2(a.y - n.fearY, a.x - n.fearX);
				goal = { a.x + std::cos(baseAng) * 5.f, a.y + std::sin(baseAng) * 5.f };
				for (int k = 0; k < 7; ++k)
				{
					const float off = ((k + 1) / 2) * (k % 2 ? 0.55f : -0.55f);
					const float ang = baseAng + off;
					const Vec2 cand = { a.x + std::cos(ang) * 6.f, a.y + std::sin(ang) * 6.f };
					if (!m_World.Blocked(cand.x, cand.y, PLAYER_RADIUS))
					{
						goal = cand;
						break;
					}
				}
			}
			NpcGo(n, a, goal, false);
			n.repathCd = 0.6f;
		}
		if (n.pathIdx < (int)n.path.size())
			NpcFollow(n, a, dt, NPC_RUN);
		return;
	}
	if (n.task == NpcTask::Flee)
	{
		n.task = NpcTask::Idle;
		n.taskT = 2.f;
	}

	switch (n.task)
	{
	case NpcTask::Hunt:
		UpdateHunt(n, a, dt, think);
		return;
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

	// idle: a polite glance at a passer-by, keep away from someone they fear (decided at 10 Hz)
	if (!think)
		return;
	const float pdx = me.x - a.x, pdy = me.y - a.y;
	if (std::fabs(pdx) < 3.5f && std::fabs(pdy) < 3.5f && Alive(me))
	{
		const float pd = Len(pdx, pdy);
		if (pd < 3.5f)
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
	m_OverheardCd = std::max(0.f, m_OverheardCd - SOCIAL_STEP);
	const Actor& me = Me();
	const int V = (int)m_Layout.villages.size();
	std::vector<std::vector<int>> byVillage(V);

	for (size_t i = 0; i < m_Npcs.size(); ++i)
	{
		const Npc& n = m_Npcs[i];
		const Actor& a = m_Actors[n.actor];
		if (!Alive(a) || n.task != NpcTask::Idle || n.chatCd > 0.f || n.fearT > 0.f)
			continue;
		const int v = VillageAt(a.x, a.y);
		if (v >= 0)
			byVillage[v].push_back((int)i);
	}

	for (int v = 0; v < V; ++v)
	{
		const std::vector<int>& list = byVillage[v];
		const float gossip = m_Def.villages[v].gossip;
		for (size_t aIdx = 0; aIdx < list.size(); ++aIdx)
		{
			const int i = list[aIdx];
			Npc& ni = m_Npcs[i];
			if (ni.task != NpcTask::Idle || ni.chatCd > 0.f)
				continue;
			const Actor& ai = m_Actors[ni.actor];
			for (size_t bIdx = aIdx + 1; bIdx < list.size(); ++bIdx)
			{
				const int j = list[bIdx];
				Npc& nj = m_Npcs[j];
				if (nj.task != NpcTask::Idle || nj.chatCd > 0.f)
					continue;
				const Actor& aj = m_Actors[nj.actor];
				if (std::fabs(ai.x - aj.x) > CHAT_RANGE || std::fabs(ai.y - aj.y) > CHAT_RANGE ||
					(ai.x - aj.x) * (ai.x - aj.x) + (ai.y - aj.y) * (ai.y - aj.y) > CHAT_RANGE * CHAT_RANGE)
					continue;
				if (Rand01() > 0.35f + gossip * 0.6f)
				{
					ni.chatCd = nj.chatCd = 2.f;
					continue;
				}
				// a chat: each passes on their hottest story the other has not heard
				const float len = 3.5f + Rand01() * 2.5f;
				ni.task = nj.task = NpcTask::Chat;
				ni.taskT = nj.taskT = len;
				ni.chatWith = j;
				nj.chatWith = i;
				ni.chatCd = (10.f + Rand01() * 14.f) / (0.4f + gossip);
				nj.chatCd = (10.f + Rand01() * 14.f) / (0.4f + gossip);
				const int toldJ = m_Rumors.Gossip(i, j, m_Time);
				const int toldI = m_Rumors.Gossip(j, i, m_Time);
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
				int overheardRumor = -1;
				if (say(i, ni, toldJ, nj))
					overheardRumor = toldJ;
				else if (say(j, nj, toldI, ni))
					overheardRumor = toldI;
				else
				{
					const std::vector<std::wstring>& chat = m_Ctx.rumorDB.Chatter(m_Rumors.MoodKey(v));
					if (!chat.empty())
						NpcSay(ni, chat[(size_t)(Rand01() * chat.size()) % chat.size()], len * 0.8f, false, false);
					NpcSay(nj, L"…", len * 0.5f, false, false);
				}
				const float meDx = ai.x - me.x, meDy = ai.y - me.y;
				const bool nearMe = std::fabs(meDx) < OVERHEAR_RANGE && std::fabs(meDy) < OVERHEAR_RANGE &&
					(meDx * meDx + meDy * meDy < OVERHEAR_RANGE * OVERHEAR_RANGE);
				if (overheardRumor >= 0 && nearMe)
					RememberPlayerRumor(overheardRumor);
				// the player catches their own name in passing
				const bool aboutMe = (ni.bubbleRumor && ni.bubbleAboutPlayer) || (nj.bubbleRumor && nj.bubbleAboutPlayer);
				if (aboutMe && m_OverheardCd <= 0.f && nearMe)
				{
					m_Toasts.Push(L"누군가 당신 이야기를 수군거립니다…", Color::Rgb(206, 180, 255));
					m_OverheardCd = 20.f;
				}
				break;
			}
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
	const bool fighting = attacker < 0 && (n.task == NpcTask::Hunt || HuntDefend(n, victim));
	if (n.role != NpcRole::Guard && !fighting)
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
		if (&o == &n || !Alive(oa) || o.indoors || o.role == NpcRole::Guard || o.stationary || o.task == NpcTask::Hunt)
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
	n.huntKills = 0;
	n.huntCd = 30.f;
	n.surpassed = false;
	a.monTarget = -1;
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
int WorldScene::ReportFact(RumorFact fact, float x, float y, int victimActor, bool corpse, float range)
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
		if (!Alive(a) || n.indoors || n.actor == victimActor)
			continue;   // asleep indoors: saw nothing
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
		return -1;
	}
	// those who saw violence are shaken
	const RumorDef* def = m_Ctx.rumorDB.Find(fact.type);
	if (def && def->valence < -0.5f)
		for (const auto& w : witnesses)
		{
			Npc& n = m_Npcs[w.first];
			if (n.role == NpcRole::Guard || n.stationary || n.actor == victimActor || n.task == NpcTask::Hunt)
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
	return id;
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
		const int c0x = std::max(0, (int)std::floor((c.x - 4.f) / World::CHUNK));
		const int c1x = std::min(m_GridN - 1, (int)std::floor((c.x + 4.f) / World::CHUNK));
		const int c0y = std::max(0, (int)std::floor((c.y - 4.f) / World::CHUNK));
		const int c1y = std::min(m_GridN - 1, (int)std::floor((c.y + 4.f) / World::CHUNK));
		for (int gy = c0y; gy <= c1y && !c.found; ++gy)
		{
			for (int gx = c0x; gx <= c1x && !c.found; ++gx)
			{
				for (int ai : m_ActorGrid[(size_t)gy * m_GridN + gx])
				{
					const Actor& a = m_Actors[ai];
					if (!IsNpc(a) || !Alive(a) || std::fabs(a.x - c.x) > 4.f || std::fabs(a.y - c.y) > 4.f)
						continue;
					Npc& n = m_Npcs[a.npc];
					const int id = m_Rumors.Report(c.fact, { { a.npc, false } }, m_Time);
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
	bool anyPending = false;
	for (const Rumor& r : all)
	{
		if (r.root != r.id)
			continue;
		for (int v = 0; v < V; ++v)
			if (!m_RumorArrived[r.id][v])
			{
				anyPending = true;
				break;
			}
		if (anyPending)
			break;
	}
	if (anyPending)
	{
		RumorVillageStats stats;
		m_Rumors.ComputeVillageStats(stats);
		for (const Rumor& r : all)
		{
			if (r.root != r.id)
				continue;
			for (int v = 0; v < V; ++v)
			{
				if (m_RumorArrived[r.id][v] || stats.Awareness(r.id, v) <= 0.f)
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
}

void WorldScene::UpdateVillageEvents(float dt)
{
	if (m_Def.events.empty() || m_Layout.villages.empty())
		return;
	m_EventT -= dt;
	if (m_EventT > 0.f)
		return;
	m_EventT = 55.f + Rand01() * 30.f;

	const int V = (int)m_Layout.villages.size();
	const int v = (int)(Rand01() * V) % V;
	const VillageDef& vd = m_Def.villages[v];
	const VillageLayout& vl = m_Layout.villages[v];

	std::vector<const VillageEventDef*> cands;
	float weightSum = 0.f;
	for (const VillageEventDef& ev : m_Def.events)
	{
		const bool match = ev.themes.empty() || std::find(ev.themes.begin(), ev.themes.end(), vd.theme) != ev.themes.end();
		if (match && ev.weight > 0.f)
		{
			cands.push_back(&ev);
			weightSum += ev.weight;
		}
	}
	if (cands.empty() || weightSum <= 0.f)
		return;
	float pick = Rand01() * weightSum;
	const VillageEventDef* ev = cands.back();
	for (const VillageEventDef* c : cands)
	{
		if ((pick -= c->weight) <= 0.f)
		{
			ev = c;
			break;
		}
	}

	std::vector<int> locals;
	for (size_t i = 0; i < m_Npcs.size(); ++i)
	{
		const Npc& n = m_Npcs[i];
		const Actor& a = m_Actors[n.actor];
		if (Alive(a) && n.village == v && !n.away)
			locals.push_back((int)i);
	}
	if (locals.empty())
		return;
	std::shuffle(locals.begin(), locals.end(), m_Rng);
	const size_t witnessCount = std::min<size_t>(3, locals.size());
	std::vector<std::pair<int, bool>> witnesses;
	for (size_t i = 0; i < witnessCount; ++i)
		witnesses.push_back({ locals[i], true });

	RumorFact f;
	f.type = ev->rumor;
	f.village = v;
	f.placeName = vd.name;
	f.subject = -1;
	const int rid = m_Rumors.Report(f, witnesses, m_Time);

	if (!ev->line.empty())
		NpcSay(m_Npcs[locals[0]], ev->line, 4.f, false, false);
	if (ev->raidCount > 0)
	{
		int deployed = 0;
		for (Monster& m : m_Monsters)
		{
			if (deployed >= ev->raidCount)
				break;
			if (m.def->elite || (m.state != MState::Idle && m.state != MState::Dead))
				continue;
			if (m.state == MState::Idle && Len(m.x - Me().x, m.y - Me().y) < 42.f)
				continue;
			for (int tries = 0; tries < 10; ++tries)
			{
				const float ang = Rand01() * 2.f * PI;
				const float rr = vl.radius + 2.5f + Rand01() * 4.f;
				const float rx = vl.center.x + std::cos(ang) * rr;
				const float ry = vl.center.y + std::sin(ang) * rr;
				if (!m_World.Blocked(rx, ry, m.def->radius) && Len(rx - Me().x, ry - Me().y) > 8.f)
				{
					m.homeX = m.x = rx;
					m.homeY = m.y = ry;
					m.hp = m.def->hp;
					m.state = MState::Wander;
					m.targetX = vl.center.x;
					m.targetY = vl.center.y;
					m.stateT = 6.f;
					m.spawnFx = 1.f;
					m.target = -1;
					++deployed;
					break;
				}
			}
		}
		for (size_t i = 0; i < witnessCount; ++i)
		{
			Npc& wn = m_Npcs[locals[i]];
			if (wn.role != NpcRole::Guard && !wn.stationary)
			{
				wn.fearT = std::max(wn.fearT, 4.f);
				wn.fearX = vl.center.x + vl.radius;
				wn.fearY = vl.center.y;
			}
		}
	}

	const float distToMe = Len(Me().x - vl.center.x, Me().y - vl.center.y);
	if (!ev->toast.empty() && (m_CurrentVillage == v || distToMe < vl.radius + 35.f))
	{
		std::wstring msg = ev->toast;
		const size_t pos = msg.find(L"{village}");
		if (pos != std::wstring::npos)
			msg.replace(pos, 9, vd.name);
		const Color tc = ev->raidCount > 0 ? Color::Rgb(255, 130, 110) : Color::Rgb(255, 218, 120);
		m_Toasts.Push(msg, tc);
		if (rid >= 0)
			RememberPlayerRumor(rid);
	}

	JsonWriter e = m_Ctx.monitor.BeginEvent("village.event");
	e.Field("zone", "village." + vd.id).Field("event", ev->id).Field("event_name", ev->name)
		.Field("rumor", ev->rumor).Field("rumor_id", rid).Field("raid_count", ev->raidCount);
	m_Ctx.monitor.Send(e);
}

// ---------------------------------------------------------------------------
// talking & player rumor involvement
// ---------------------------------------------------------------------------
void WorldScene::RememberPlayerRumor(int rumorId)
{
	const Rumor* r = m_Rumors.Get(rumorId);
	if (!r || r->heat <= 0.05f)
		return;
	for (size_t i = 0; i < m_PlayerRumors.size(); ++i)
	{
		const Rumor* o = m_Rumors.Get(m_PlayerRumors[i]);
		if (o && o->root == r->root)
		{
			m_PlayerRumors[i] = rumorId;
			return;
		}
	}
	if (m_PlayerRumors.size() >= 6)
	{
		size_t cold = 0;
		float minHeat = 1e9f;
		for (size_t i = 0; i < m_PlayerRumors.size(); ++i)
		{
			const Rumor* o = m_Rumors.Get(m_PlayerRumors[i]);
			const float h = o ? o->heat : 0.f;
			if (h < minHeat)
			{
				minHeat = h;
				cold = i;
			}
		}
		m_PlayerRumors[cold] = rumorId;
		return;
	}
	m_PlayerRumors.push_back(rumorId);
}

std::wstring WorldScene::RumorSummary(int rumorId) const
{
	const Rumor* r = m_Rumors.Get(rumorId);
	if (!r)
		return L"소문";
	const std::wstring origin = (r->origin >= 0 && r->origin < (int)m_Def.villages.size())
		? (L"[" + m_Def.villages[r->origin].name + L"] ") : std::wstring();
	const std::wstring subj = r->subjectKnown && !r->fact.subjectName.empty() ? r->fact.subjectName : std::wstring(L"외지인");
	if (r->denied)
		return origin + subj + L"의 해명";
	const std::string& t = r->fact.type;
	if (t == "murder") return origin + (r->subjectKnown ? subj + L"의 살인 소문" : L"마을 살인 사건");
	if (t == "assault") return origin + (r->subjectKnown ? subj + L"의 폭행 소문" : L"폭행 사건");
	if (t == "pk") return origin + L"모험가 결투 소문";
	if (t == "slain_by_monster") return origin + L"괴물 습격 피해 소식";
	if (t == "monster_hunt") return origin + subj + L"의 괴물 퇴치";
	if (t == "elite_slain") return origin + subj + L"의 왕슬라임 처치";
	if (t == "outlaw_slain") return origin + subj + L"의 현상범 처치";
	if (t == "rescue") return origin + subj + L"의 주민 구조";
	if (t == "newcomer") return origin + r->fact.victimName + L" 이사 소식";
	if (t == "favor") return origin + subj + L"의 선행";
	if (t == "festival") return origin + L"마을 잔치 소식";
	if (t == "bumper_crop") return origin + L"풍년과 호황 소식";
	if (t == "poor_harvest") return origin + L"흉년 걱정 소문";
	if (t == "monster_raid") return origin + L"괴물 무리 습격 소식";
	return origin + L"마을 소문";
}

std::vector<int> WorldScene::SpreadableRumorsFor(int npc) const
{
	std::vector<int> out;
	for (size_t i = m_PlayerRumors.size(); i-- > 0;)
	{
		const int rid = m_PlayerRumors[i];
		const Rumor* r = m_Rumors.Get(rid);
		if (!r || r->heat <= 0.06f)
			continue;
		if (!m_Rumors.NpcKnowsRoot(npc, r->root) || r->denied)
		{
			out.push_back(rid);
			if (out.size() >= 3)
				break;
		}
	}
	return out;
}

int WorldScene::NearestTalkable() const
{
	const Actor& me = Me();
	int best = -1;
	float bestD = TALK_RANGE;
	for (const Npc& n : m_Npcs)
	{
		const Actor& a = m_Actors[n.actor];
		if (!Alive(a) || n.indoors || n.task == NpcTask::Flee || n.task == NpcTask::Defend || n.fearT > 0.f)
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
	m_AskRumorId = -1;
	m_AskFollowNode.clear();
	const int v = n.village;
	const Belief* aboutMe = m_Rumors.AboutActor(a.npc, 0);
	std::string node;

	if (n.special)
	{
		// <id>_greet for the first meeting, then <id>_again_<tone of the first reply> / <id>_again,
		// or <id>_bark1..3 for neighbours who only make small talk
		auto has = [&](const std::string& id) { return m_Ctx.dialogues.Find(id) != nullptr; };
		const std::string tone = n.tone.empty() ? std::string("polite") : n.tone;
		if (!n.greeted && has(n.id + "_greet"))
			node = n.id + "_greet";
		else if (has(n.id + "_again_" + tone))
			node = n.id + "_again_" + tone;
		else if (has(n.id + "_again"))
			node = n.id + "_again";
		else
			node = n.id + "_bark" + std::to_string(1 + (n.barkIndex++ % 3));
		// a neighbour who heard something about you brings it up first
		const Rumor* r = aboutMe ? m_Rumors.Get(aboutMe->rumor) : nullptr;
		if (r && n.greeted && r->root != n.askedRumor && r->heat > 0.1f && !r->denied)
		{
			n.askedRumor = r->root;
			RememberPlayerRumor(aboutMe->rumor);
			const bool bad = r->def->valence < 0.f;
			const std::wstring line = (bad ? L"저… 이상한 얘기를 들었어요. " : L"얘기 들었어요! ") + m_Rumors.Line(a.npc, *aboutMe);
			if (bad)
			{
				DialogueNode dn;
				dn.speaker = n.id;
				dn.face = "worried";
				dn.text = line;
				dn.choices.push_back({ "deny", 0, L"그건 오해예요. 제가 한 일이 아닙니다.", "", "rumor:deny" });
				dn.choices.push_back({ "admit", 0, L"사실입니다… 앞으로 조심하겠습니다.", "", "rumor:admit" });
				dn.choices.push_back({ "blame", 0, L"제가 아니라 다른 모험가 소행이에요!", "", "rumor:blame" });
				m_AskRumorId = aboutMe->rumor;
				m_AskFollowNode = node;
				m_Dialogue.StartNode(dn);
			}
			else
				m_Dialogue.StartLine(n.id, L"", Color(), "happy", line, node);
		}
		else if (QuestTalk(a.npc, node))
		{
			// a favour to hand in, check on or offer (WorldLife.cpp)
		}
		else if (n.greeted)
		{
			const std::vector<int> spread = SpreadableRumorsFor(a.npc);
			const bool shopkeeper = IsShopkeeper(n);
			if (!spread.empty() || shopkeeper)
			{
				const DialogueNode* base = m_Ctx.dialogues.Find(node);
				DialogueNode dn;
				dn.speaker = n.id;
				dn.face = base ? base->face : "normal";
				dn.text = base ? base->text : L"안녕하세요!";
				if (shopkeeper)
					dn.choices.push_back({ "shop", 0, L"가게 물건을 구경한다.", "", "shop" });
				dn.choices.push_back({ "talk", 0, L"평소처럼 이야기를 나눈다.", "", "talk:" + node });
				const size_t maxSpread = shopkeeper ? 2 : 3;
				for (size_t k = 0; k < spread.size() && k < maxSpread; ++k)
					dn.choices.push_back({ "spread", 0, RumorSummary(spread[k]) + L" 이야기 전하기", "", "spread:" + std::to_string(spread[k]) });
				dn.choices.push_back({ "close", 0, L"다음에 또 봬요.", "", "close" });
				m_Dialogue.StartNode(dn);
			}
			else
				m_Dialogue.Start(node);
		}
		else
			m_Dialogue.Start(node);
	}
	else
	{
		std::wstring text;
		const Rumor* r = aboutMe ? m_Rumors.Get(aboutMe->rumor) : nullptr;
		const bool coldShoulder = r && r->def->valence < 0.f && !r->denied && (m_Rumors.Mood(v).trust < 35.f || aboutMe->witnessed);
		if (coldShoulder)
		{
			const std::vector<std::wstring>& cold = m_Ctx.rumorDB.Chatter("distrust");
			text = cold.empty() ? std::wstring(L"…") : cold[(size_t)(Rand01() * cold.size()) % cold.size()];
		}
		else if (const Belief* h = m_Rumors.Hottest(a.npc))
		{
			text = m_Rumors.Line(a.npc, *h);
			RememberPlayerRumor(h->rumor);
		}
		else
		{
			const std::vector<std::wstring>& chat = m_Ctx.rumorDB.Chatter(m_Rumors.MoodKey(v));
			text = chat.empty() ? std::wstring(L"안녕하세요.") : chat[(size_t)(Rand01() * chat.size()) % chat.size()];
		}
		const std::vector<int> spread = coldShoulder ? std::vector<int>() : SpreadableRumorsFor(a.npc);
		const bool shopkeeper = IsShopkeeper(n);
		if (!spread.empty() || shopkeeper)
		{
			DialogueNode dn;
			dn.face = coldShoulder ? "worried" : "normal";
			dn.text = text;
			if (shopkeeper)
				dn.choices.push_back({ "shop", 0, L"물건을 사고판다.", "", "shop" });
			const size_t maxSpread = shopkeeper ? 2 : 3;
			for (size_t k = 0; k < spread.size() && k < maxSpread; ++k)
				dn.choices.push_back({ "spread", 0, RumorSummary(spread[k]) + L" 이야기 전하기", "", "spread:" + std::to_string(spread[k]) });
			dn.choices.push_back({ "close", 0, L"그렇군요. 잘 지내세요.", "", "close" });
			m_Dialogue.StartNode(dn, a.name, RoleColor(n.role));
		}
		else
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
	const Actor& a = m_Actors[n.actor];

	if (!c.action.empty())
	{
		if (c.action == "shop")
		{
			OpenShop(m_TalkNpc);
			return;
		}
		if (c.action == "close")
		{
			m_Dialogue.Close();
			return;
		}
		if (c.action.rfind("quest:accept:", 0) == 0)
		{
			AcceptQuest(std::atoi(c.action.substr(13).c_str()));
			m_Dialogue.StartLine(n.id, L"", Color(), "happy", L"정말 고마워요! 기다리고 있을게요.");
			return;
		}
		if (c.action == "quest:later")
		{
			m_Dialogue.StartLine(n.id, L"", Color(), "normal", L"그래요, 마음이 바뀌면 다시 말해 줘요.");
			return;
		}
		if (c.action.rfind("talk:", 0) == 0)
		{
			m_Dialogue.Start(c.action.substr(5));
			return;
		}
		if (c.action == "rumor:deny")
		{
			const int ver = m_Rumors.Rebut(m_TalkNpc, m_AskRumorId, m_Time);
			if (ver < 0)
			{
				n.affinity -= 5;
				m_Toasts.Push(a.name + L"은(는) 직접 목격했다며 믿지 않습니다", Color::Rgb(220, 130, 120));
				m_Dialogue.StartLine(n.id, L"", Color(), "worried", L"…내 두 눈으로 직접 봤는데 그런 말씀 마세요.", m_AskFollowNode);
			}
			else
			{
				n.affinity += 2;
				RememberPlayerRumor(ver);
				m_Toasts.Push(L"오해를 해명했습니다 · 반박 소문이 퍼집니다", Color::Rgb(130, 200, 255));
				m_Dialogue.StartLine(n.id, L"", Color(), "normal", L"정말인가요? 말씀 들으니 마음이 놓이네요. 다른 분들께도 사실대로 얘기해 둘게요.", m_AskFollowNode);
				JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.rebut");
				e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("rumor", m_AskRumorId).Field("mode", "deny");
				m_Ctx.monitor.Send(e);
			}
			return;
		}
		if (c.action == "rumor:admit")
		{
			m_Rumors.Admit(m_TalkNpc, m_AskRumorId, m_Time);
			n.affinity += 1;
			m_Toasts.Push(L"솔직하게 인정했습니다", Color::Rgb(220, 180, 120));
			m_Dialogue.StartLine(n.id, L"", Color(), "worried", L"솔직히 말씀해 주시니 그나마 다행이네요… 앞으로는 조심해 주세요.", m_AskFollowNode);
			JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.rebut");
			e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("rumor", m_AskRumorId).Field("mode", "admit");
			m_Ctx.monitor.Send(e);
			return;
		}
		if (c.action == "rumor:blame")
		{
			int suspectIdx = -1;
			for (size_t i = 1; i < m_Actors.size(); ++i)
			{
				const Actor& ba = m_Actors[i];
				if (IsNpc(ba) || !Alive(ba))
					continue;
				if (suspectIdx < 0 || Flagged(ba))
					suspectIdx = (int)i;
			}
			const RumorSuspect sus = suspectIdx >= 0 ? RumorSuspect{ suspectIdx, m_Actors[suspectIdx].name, false }
				: RumorSuspect{ 1, L"붉은늑대", false };
			const int ver = m_Rumors.BlameOther(m_TalkNpc, m_AskRumorId, sus, m_Time);
			if (ver < 0)
			{
				n.affinity -= 10;
				m_Toasts.Push(a.name + L"에게 거짓말이 통하지 않았습니다", Color::Rgb(230, 100, 100));
				m_Dialogue.StartLine(n.id, L"", Color(), "worried", L"남 탓하지 마세요. 내가 직접 봤단 말이에요!", m_AskFollowNode);
			}
			else
			{
				RememberPlayerRumor(ver);
				m_Toasts.Push(sus.name + L"에게 혐의를 돌렸습니다", Color::Rgb(206, 150, 255));
				m_Dialogue.StartLine(n.id, L"", Color(), "worried", L"어머, " + sus.name + L" 소행이었단 말이에요? 마을 사람들한테도 조심하라고 해야겠네…", m_AskFollowNode);
				JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.rebut");
				e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("rumor", m_AskRumorId)
					.Field("mode", "blame").Field("blamed", sus.name);
				m_Ctx.monitor.Send(e);
			}
			return;
		}
		if (c.action.rfind("spread:", 0) == 0)
		{
			const int rid = std::atoi(c.action.substr(7).c_str());
			const bool ok = m_Rumors.PlayerSpread(m_TalkNpc, rid, m_Time);
			const Rumor* sr = m_Rumors.Get(rid);
			const bool good = sr && (sr->denied || sr->def->valence > 0.f);
			const std::wstring reply = ok
				? (good ? std::wstring(L"정말요? 좋은 소식이네요! 다른 주민들에게도 전해 줄게요.")
					: std::wstring(L"세상에, 그런 일이 있었단 말이에요…? 다들 조심해야겠어요."))
				: std::wstring(L"아, 그 얘기는 저도 이미 들어서 알고 있어요.");
			if (ok)
			{
				m_Toasts.Push(a.name + L"에게 소문을 전했습니다", Color::Rgb(206, 180, 255));
				JsonWriter e = m_Ctx.monitor.BeginEvent("rumor.player_spread");
				e.Field("zone", "village." + m_Def.villages[n.village].id).Field("npc", n.id).Field("rumor", rid);
				m_Ctx.monitor.Send(e);
			}
			m_Dialogue.StartLine(n.special ? n.id : "", n.special ? L"" : a.name, n.special ? Color() : RoleColor(n.role),
				good ? "happy" : "worried", reply);
			return;
		}
	}

	n.affinity += c.affinity;
	if (n.tone.empty())
		n.tone = c.tone;
	const std::wstring amount = (c.affinity >= 0 ? L"+" : L"") + std::to_wstring(c.affinity);
	m_Toasts.Push(a.name + L"  호감도 " + amount,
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
	static const char* const TASKS[] = { "idle", "walking", "chatting", "talking", "fleeing", "defending", "traveling", "sleeping" };
	static const char* const ROLES[] = { "farmer", "fisher", "merchant", "woodcutter", "elder", "kid", "guard", "youth", "carrier", "special" };
	static const char* const STATE_NAMES[] = {
		"idle", "wander", "chase", "windup", "attack", "recover", "stunned", "return", "dying", "dead" };
	const Actor& me = Me();
	const int V = (int)m_Layout.villages.size();
	const std::vector<Rumor>& rumors = m_Rumors.All();
	RumorVillageStats stats;
	m_Rumors.ComputeVillageStats(stats);

	std::vector<std::vector<int>> byVillage(V);
	for (size_t i = 0; i < m_Npcs.size(); ++i)
	{
		const int v = m_Npcs[i].village;
		if (v >= 0 && v < V)
			byVillage[v].push_back((int)i);
	}
	struct RootMeta { int nver = 0; bool blamed = false; int maxExag = 0; };
	std::vector<RootMeta> rootMeta(rumors.size());
	std::vector<const Rumor*> rootList;
	rootList.reserve(rumors.size());
	for (const Rumor& r : rumors)
	{
		if (r.root == r.id)
			rootList.push_back(&r);
		else if (r.root >= 0 && r.root < (int)rootMeta.size())
		{
			RootMeta& rm = rootMeta[r.root];
			++rm.nver;
			rm.blamed = rm.blamed || r.misattributed;
			rm.maxExag = std::max(rm.maxExag, r.exaggeration);
		}
	}

	// ---- villages: people, mood, what they believe
	for (int v = 0; v < V; ++v)
	{
		const VillageDef& vd = m_Def.villages[v];
		const VillageLayout& vl = m_Layout.villages[v];
		const VillageMood& mood = m_Rumors.Mood(v);
		int total = 0, alive = 0, specials = 0, chatting = 0, talking = 0, walking = 0, fleeing = 0, away = 0, guards = 0, sleeping = 0;
		for (int ni : byVillage[v])
		{
			const Npc& n = m_Npcs[ni];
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
			sleeping += n.indoors;
		}
		int known = 0;
		for (const Rumor* r : rootList)
			if (stats.Awareness(r->id, v) > 0.f)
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
			.Field("sleeping", sleeping)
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
		for (int ni : byVillage[v])
		{
			const Npc& n = m_Npcs[ni];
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
		for (const Rumor* r : rootList)
		{
			const float aw = stats.Awareness(r->id, v);
			if (aw <= 0.f)
				continue;
			w.BeginObject()
				.Field("id", r->id)
				.Field("type", r->fact.type)
				.Field("subject", r->fact.subjectName)
				.Field("about_player", r->fact.subjectIsPlayer)
				.Field("valence", (double)r->def->valence)
				.Field("heat", (double)r->heat)
				.Field("awareness", (double)aw)
				.Field("belief", (double)stats.AvgBelief(r->id, v))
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
			.Field("day", m_Day)
			.Field("hour", (double)Hour())
			.Field("darkness", (double)Darkness())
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

		static const char* const QUEST_STAGES[] = { "none", "accepted", "ready", "done" };
		w.Key("quests").BeginArray();
		for (size_t q = 0; q < m_Quests.size(); ++q)
		{
			const QuestDef& d = m_Def.quests[q];
			w.BeginObject()
				.Field("id", d.id)
				.Field("title", d.title)
				.Field("giver", d.giver)
				.Field("kind", d.kind)
				.Field("stage", QUEST_STAGES[m_Quests[q].state])
				.Field("progress", m_Quests[q].progress)
				.Field("count", d.count)
				.EndObject();
		}
		w.EndArray();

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
		const int roots = (int)rootList.size();
		const int versions = (int)rumors.size() - roots;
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
		std::vector<const Rumor*> list = rootList;
		std::sort(list.begin(), list.end(), [](const Rumor* a, const Rumor* b) { return a->heat > b->heat; });
		if (list.size() > 30)
			list.resize(30);
		for (const Rumor* r : list)
		{
			const RootMeta& rm = rootMeta[r->id];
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
				.Field("versions", rm.nver)
				.Field("misattributed", rm.blamed)
				.Field("max_exaggeration", rm.maxExag);
			w.Key("awareness").BeginArray();
			for (int v = 0; v < V; ++v)
				w.Value((double)stats.Awareness(r->id, v));
			w.EndArray();
			w.EndObject();
		}
		w.EndArray();
		w.EndObject();
	}
}
