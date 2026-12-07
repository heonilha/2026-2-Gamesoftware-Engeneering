#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

// A living village: the clock and the day/night cycle, who sleeps when (Assets/data/schedule.txt),
// lamps at night, the named neighbours of every village (world.txt "special:"), and the favours
// they ask of the player (Assets/data/quests.txt). Design: docs/world_design.md section 6.

using namespace Ui;

namespace
{
	float Len(float x, float y) { return std::sqrt(x * x + y * y); }
	float Lerp(float a, float b, float t) { return a + (b - a) * t; }

	const char* const ROLE_KEYS[] = { "farmer", "fisher", "merchant", "woodcutter", "elder", "kid", "guard", "youth", "carrier", "special" };
	const wchar_t* const PHASE_NAMES[PHASE_COUNT] = { L"새벽", L"아침", L"낮", L"저녁", L"밤" };
	const Color C_QUEST = Color::Rgb(255, 214, 110);
}

// ---------------------------------------------------------------------------
// clock
// ---------------------------------------------------------------------------
const char* WorldScene::RoleKey(NpcRole role) const
{
	return ROLE_KEYS[(int)role];
}

float WorldScene::Hour() const
{
	return m_Clock / m_Def.dayLength * 24.f;
}

int WorldScene::Phase() const
{
	const float h = Hour();
	if (h >= 5.f && h < 7.f) return PHASE_DAWN;
	if (h >= 7.f && h < 11.f) return PHASE_MORNING;
	if (h >= 11.f && h < 17.f) return PHASE_DAY;
	if (h >= 17.f && h < 20.f) return PHASE_EVENING;
	return PHASE_NIGHT;
}

// 0 by day .. ~0.55 in the middle of the night
float WorldScene::Darkness() const
{
	const float h = Hour();
	if (h >= 7.f && h < 17.f) return 0.f;
	if (h >= 17.f && h < 20.f) return Lerp(0.f, 0.3f, (h - 17.f) / 3.f);
	if (h >= 20.f && h < 22.f) return Lerp(0.3f, 0.55f, (h - 20.f) / 2.f);
	if (h >= 5.f && h < 7.f) return Lerp(0.45f, 0.f, (h - 5.f) / 2.f);
	if (h >= 4.f && h < 5.f) return Lerp(0.55f, 0.45f, h - 4.f);
	return 0.55f;
}

std::wstring WorldScene::ClockText() const
{
	const int minutes = (int)(Hour() * 60.f);
	wchar_t buf[48];
	swprintf_s(buf, L"%d일차 %02d:%02d · %ls", m_Day, (minutes / 60) % 24, minutes % 60, PHASE_NAMES[Phase()]);
	return buf;
}

void WorldScene::UpdateClock(float dt)
{
	const int before = Phase();
	m_Clock += dt;
	if (m_Clock >= m_Def.dayLength)
	{
		m_Clock -= m_Def.dayLength;
		++m_Day;
		JsonWriter e = m_Ctx.monitor.BeginEvent("world.new_day");
		e.Field("zone", "world.wilds").Field("day", m_Day);
		m_Ctx.monitor.Send(e);
	}
	const int now = Phase();
	if (now != before)
	{
		if (now == PHASE_EVENING)
			m_Toasts.Push(L"해가 기울기 시작합니다 · 주민들이 하나둘 집으로 돌아갑니다", Color::Rgb(255, 180, 120));
		else if (now == PHASE_NIGHT)
			m_Toasts.Push(L"밤이 되었습니다 · 들판의 괴물이 더 사나워집니다", Color::Rgb(150, 160, 255));
		else if (now == PHASE_MORNING)
			m_Toasts.Push(L"아침이 밝았습니다 · " + std::to_wstring(m_Day) + L"일차", Color::Rgb(255, 230, 150));
	}
}

// Monsters notice prey from farther away in the dark.
float WorldScene::AggroScale() const
{
	return 1.f + 0.35f * Clamp01(Darkness() / 0.55f);
}

bool WorldScene::ShouldSleep(const Npc& n) const
{
	if (n.away || n.respawnT >= 0.f)
		return false;
	const RoutineDef& rt = m_Def.Routine(RoleKey(n.role));
	if (!rt.sleeps)
		return false;
	const float h = Hour();
	return n.bedHour > n.wakeHour ? (h >= n.bedHour || h < n.wakeHour) : (h >= n.bedHour && h < n.wakeHour);
}

void WorldScene::AssignSleepHours(Npc& n)
{
	const RoutineDef& rt = m_Def.Routine(RoleKey(n.role));
	n.bedHour = std::min(23.9f, Lerp(rt.bedFrom, rt.bedTo, Rand01()));
	n.wakeHour = Lerp(rt.wakeFrom, rt.wakeTo, Rand01());
}

// Darkness over the world, then warm lamp light and the player's lantern on top of it.
// Drawn darker than Darkness() (which also drives gameplay: monster aggro) so a night reads as
// night: a deep blue wash, darker screen edges, lit doorsteps and wide lamp pools.
void WorldScene::DrawNight()
{
	const float dark = std::min(0.72f, Darkness() * 1.28f);
	if (dark <= 0.01f)
		return;
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	const float h = Hour();
	// dusk is warm, the night blue
	const float warm = h >= 16.f && h < 21.f ? Clamp01((21.f - h) / 3.f) : (h >= 4.f && h < 7.f ? 0.4f : 0.f);
	const Color tint(Lerp(0.02f, 0.32f, warm), Lerp(0.035f, 0.16f, warm), Lerp(0.13f, 0.08f, warm), dark);
	m_R->DrawRect(0.f, 0.f, W, H, tint);

	const float k = Clamp01((dark - 0.08f) / 0.45f);
	if (k <= 0.f)
		return;
	// the edges of the view fall off into the dark
	PanelStyle vig;
	vig.radius = 280.f;
	vig.fillTop = vig.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	vig.shadow = Color(0.01f, 0.015f, 0.05f, 0.55f * k);
	vig.shadowSize = 260.f;
	vig.shadowOffsetY = 0.f;
	vig.inverseShadow = true;
	m_R->DrawPanel(W * 0.08f, H * 0.1f, W * 0.84f, H * 0.8f, vig);

	const Actor& me = Me();
	auto glow = [&](float cx, float cy, float rx, float ry, const Color& c) {
		FxParams g;
		g.type = FxType::Glow;
		g.cx = cx;
		g.cy = cy;
		g.rx = rx;
		g.ry = ry;
		g.color = c;
		g.color2 = c;
		m_R->DrawFx(g);
	};
	auto onScreen = [&](float wx, float wy, float& sx, float& sy) {
		if (std::fabs(wx - me.x) > 24.f || std::fabs(wy - me.y) > 24.f)
			return false;
		ToScreen(wx, wy, sx, sy);
		return sx > -200.f && sx < W + 200.f && sy > -200.f && sy < H + 300.f;
	};
	// someone is still up in most houses: light spills onto the doorstep
	for (size_t v = 0; v < m_Layout.villages.size(); ++v)
	{
		const auto& houses = m_Layout.villages[v].houses;
		for (size_t i = 0; i < houses.size(); ++i)
		{
			if ((v * 7 + i * 3) % 5 == 0)
				continue;   // a few are dark
			float sx, sy;
			if (!onScreen(houses[i].door.x, houses[i].door.y, sx, sy))
				continue;
			glow(sx, sy - 10.f, 70.f, 32.f, Color(1.f, 0.7f, 0.36f, 0.32f * k));
		}
	}
	for (const Vec2& l : m_Lamps)
	{
		float sx, sy;
		if (!onScreen(l.x, l.y, sx, sy))
			continue;
		glow(sx, sy - 4.f, 165.f, 80.f, Color(1.f, 0.7f, 0.36f, 0.48f * k));    // pool on the ground
		glow(sx, sy - 60.f, 60.f, 60.f, Color(1.f, 0.82f, 0.5f, 0.35f * k));    // halo
		glow(sx, sy - 60.f, 26.f, 26.f, Color(1.f, 0.93f, 0.72f, 0.9f * k));    // bulb
	}
	if (Alive(me))
	{
		float sx, sy;
		ToScreen(me.x, me.y, sx, sy);
		glow(sx, sy - 30.f, 160.f, 100.f, Color(1.f, 0.85f, 0.62f, 0.26f * k));
	}
}

// ---------------------------------------------------------------------------
// named neighbours of every village
// ---------------------------------------------------------------------------
Vec2 WorldScene::SpecialPost(int village, const std::string& post) const
{
	const VillageLayout& vl = m_Layout.villages[village];
	Vec2 p = { vl.center.x + 2.f, vl.center.y + 2.5f };
	if (post == "hall" && vl.hall.x != 0.f) p = { vl.hall.x + 0.8f, vl.hall.y + 0.5f };
	else if (post == "shop" && vl.shop.x != 0.f) p = { vl.shop.x + 1.f, vl.shop.y + 0.4f };
	else if (post == "farm" && vl.farm.x != 0.f) p = vl.farm;
	else if (post == "pavilion" && vl.pavilion.x != 0.f) p = vl.pavilion;
	else if (post == "work" && !vl.work.empty()) p = vl.work.front();
	else if (post.rfind("house:", 0) == 0)
	{
		const std::string sprite = post.substr(6);
		for (const HouseSlot& hs : vl.houses)
			if (hs.sprite == sprite)
			{
				p = { hs.door.x + 0.6f, hs.door.y + 0.3f };
				break;
			}
	}
	if (m_World.Blocked(p.x, p.y, PLAYER_RADIUS))
		p = { vl.center.x + 2.f, vl.center.y + 2.5f };
	return p;
}

int WorldScene::SpawnSpecials(int village)
{
	const VillageDef& vd = m_Def.villages[village];
	int count = 0;
	for (const SpecialDef& sd : vd.specials)
	{
		// the first look that has been rendered wins: a dedicated model, otherwise a stand-in
		std::string look = sd.looks.empty() ? std::string("young_a") : sd.looks.back();
		for (const std::string& l : sd.looks)
			if (m_Ctx.atlas.Find(l + "_down_idle_0"))
			{
				look = l;
				break;
			}
		const SpeakerInfo* info = FindSpeaker(sd.id);
		const NpcRole role = sd.mode == "carrier" ? NpcRole::Carrier : NpcRole::Special;
		const int ni = AddNpc(village, look, role, info ? std::wstring(info->name) : std::wstring(sd.id.begin(), sd.id.end()), sd.id, true);
		Npc& n = m_Npcs[ni];
		Actor& a = m_Actors[n.actor];
		n.stationary = sd.mode == "post";
		n.female = n.female || sd.id == "sohee" || sd.id == "sunja" || sd.id == "woman" || sd.id == "malsun";
		if (n.stationary)
		{
			n.post = SpecialPost(village, sd.post);
			n.postFacing = Facing::Down;
			a.x = n.post.x;
			a.y = n.post.y;
		}
		++count;
	}
	return count;
}

// ---------------------------------------------------------------------------
// favours (quests)
// ---------------------------------------------------------------------------
int WorldScene::NpcById(const std::string& id) const
{
	for (size_t i = 0; i < m_Npcs.size(); ++i)
		if (m_Npcs[i].id == id)
			return (int)i;
	return -1;
}

std::wstring WorldScene::SpeakerName(const std::string& id) const
{
	if (const SpeakerInfo* sp = FindSpeaker(id))
		return sp->name;
	const int ni = NpcById(id);
	return ni >= 0 ? m_Actors[m_Npcs[ni].actor].name : std::wstring(id.begin(), id.end());
}

bool WorldScene::QuestAvailable(int q) const
{
	const QuestDef& d = m_Def.quests[q];
	if (m_Quests[q].state != QUEST_NONE)
		return false;
	if (!d.prereq.empty())
	{
		const int pq = m_Def.FindQuest(d.prereq);
		if (pq >= 0 && m_Quests[pq].state != QUEST_DONE)
			return false;
	}
	const int giver = NpcById(d.giver);
	return giver >= 0 && m_Npcs[giver].greeted;
}

std::wstring WorldScene::QuestProgressText(int q) const
{
	const QuestDef& d = m_Def.quests[q];
	const QuestState& s = m_Quests[q];
	if (s.state == QUEST_READY)
		return SpeakerName(d.kind == "deliver" ? d.target : d.giver) + L"에게 돌아가기";
	if (d.kind == "deliver")
		return L"받는 사람: " + SpeakerName(d.target);
	if (d.kind == "reputation")
	{
		const int v = m_Def.Find(d.village);
		const int now = v >= 0 ? (int)m_Rumors.Mood(v).trust : 0;
		return L"지금 평판 " + std::to_wstring(now) + L" / " + std::to_wstring(d.count);
	}
	if (d.kind == "bring")
		return L"가진 수 " + std::to_wstring(std::min(d.count, m_P.Count(d.target))) + L" / " + std::to_wstring(d.count);
	return std::to_wstring(s.progress) + L" / " + std::to_wstring(d.count);
}

void WorldScene::SetQuestState(int q, int state)
{
	m_Quests[q].state = state;
	static const char* const NAMES[] = { "none", "accepted", "ready", "done" };
	const QuestDef& d = m_Def.quests[q];
	const int giver = NpcById(d.giver);
	JsonWriter e = m_Ctx.monitor.BeginEvent("quest.stage");
	e.Field("zone", giver >= 0 ? "village." + m_Def.villages[m_Npcs[giver].village].id : std::string("world.wilds"))
		.Field("quest", d.id).Field("stage", NAMES[state]).Field("label", d.title);
	m_Ctx.monitor.Send(e);
}

void WorldScene::AcceptQuest(int q)
{
	if (q < 0 || q >= (int)m_Quests.size() || m_Quests[q].state != QUEST_NONE)
		return;
	m_Quests[q].progress = 0;
	SetQuestState(q, QUEST_ACTIVE);
	m_Toasts.Push(L"새 부탁: " + m_Def.quests[q].title, C_QUEST, m_Ctx.atlas.Find("marker_quest"));
}

void WorldScene::OnQuestKill(const MonsterDef& def, float x, float y)
{
	for (size_t q = 0; q < m_Quests.size(); ++q)
	{
		const QuestDef& d = m_Def.quests[q];
		QuestState& s = m_Quests[q];
		if (s.state != QUEST_ACTIVE || d.kind != "hunt" || (d.target != "any" && d.target != def.id))
			continue;
		if (!d.village.empty())
		{
			const int v = m_Def.Find(d.village);
			if (v < 0)
				continue;
			const VillageLayout& vl = m_Layout.villages[v];
			if (Len(x - vl.center.x, y - vl.center.y) > vl.radius + 40.f)
				continue;
		}
		if (++s.progress >= d.count)
		{
			s.progress = d.count;
			SetQuestState((int)q, QUEST_READY);
			m_Toasts.Push(L"부탁을 해냈습니다: " + d.title + L" · " + SpeakerName(d.giver) + L"에게 돌아가세요", C_QUEST);
		}
	}
}

void WorldScene::UpdateQuests(float dt)
{
	m_QuestT += dt;
	if (m_QuestT < 1.f)
		return;
	m_QuestT = 0.f;
	for (size_t q = 0; q < m_Quests.size(); ++q)
	{
		const QuestDef& d = m_Def.quests[q];
		if (m_Quests[q].state != QUEST_ACTIVE || d.kind != "reputation")
			continue;
		const int v = m_Def.Find(d.village);
		if (v >= 0 && m_Rumors.Mood(v).trust >= (float)d.count)
		{
			SetQuestState((int)q, QUEST_READY);
			m_Toasts.Push(L"마을의 신뢰를 얻었습니다: " + d.title + L" · " + SpeakerName(d.giver) + L"에게 돌아가세요", C_QUEST);
		}
	}
}

void WorldScene::CompleteQuest(int q, int receiverNpc)
{
	const QuestDef& d = m_Def.quests[q];
	SetQuestState(q, QUEST_DONE);
	std::wstring reward;
	if (d.gold > 0)
	{
		m_P.gold += d.gold;
		m_GoldEarned += d.gold;
		reward += L" · +" + std::to_wstring(d.gold) + L" G";
	}
	if (!d.item.empty() && d.itemCount > 0)
	{
		m_P.AddItem(d.item, d.itemCount);
		if (const ItemDef* it = m_Ctx.rpg.Item(d.item))
			reward += L" · " + it->name + L" ×" + std::to_wstring(d.itemCount);
	}
	m_Toasts.Push(L"부탁 완료: " + d.title + reward, C_QUEST, m_Ctx.atlas.Find("heart"));
	if (d.exp > 0)
		AddExp(d.exp);
	const int giver = NpcById(d.giver);
	if (giver >= 0)
		m_Npcs[giver].affinity += d.affinity;

	// the village tells the story: the one who was helped is the first witness
	const int who = receiverNpc >= 0 ? receiverNpc : giver;
	if (who >= 0)
	{
		const Actor& wa = m_Actors[m_Npcs[who].actor];
		RumorFact f;
		f.type = d.rumor.empty() ? std::string("favor") : d.rumor;
		f.subject = 0;
		f.subjectName = Me().name;
		f.subjectIsPlayer = true;
		f.victimName = SpeakerName(d.giver);
		f.village = m_Npcs[who].village;
		f.placeName = m_Def.villages[m_Npcs[who].village].name;
		const int rid = ReportFact(f, wa.x, wa.y, -1, false, 10.f);
		if (rid >= 0)
			RememberPlayerRumor(rid);
	}
}

// Favours come first when you talk to a named neighbour: a delivery for them, a finished favour
// to hand in, progress on one in hand, or a new request. Returns true when it started a dialogue.
bool WorldScene::QuestTalk(int npcIdx, const std::string& followNode)
{
	Npc& n = m_Npcs[npcIdx];
	const int Q = (int)m_Quests.size();
	// a letter or message addressed to this person (no introduction needed)
	for (int q = 0; q < Q; ++q)
	{
		const QuestDef& d = m_Def.quests[q];
		if (m_Quests[q].state == QUEST_ACTIVE && d.kind == "deliver" && d.target == n.id)
		{
			CompleteQuest(q, npcIdx);
			m_Dialogue.StartLine(n.id, L"", Color(), "happy", d.done, n.greeted ? std::string() : followNode);
			return true;
		}
	}
	if (!n.greeted)
		return false;
	for (int q = 0; q < Q; ++q)
	{
		const QuestDef& d = m_Def.quests[q];
		if (d.giver != n.id)
			continue;
		QuestState& s = m_Quests[q];
		if (s.state == QUEST_ACTIVE && d.kind == "bring" && m_P.Count(d.target) >= d.count)
		{
			for (int k = 0; k < d.count; ++k)
				m_P.Consume(d.target);
			CompleteQuest(q, npcIdx);
			m_Dialogue.StartLine(n.id, L"", Color(), "happy", d.done);
			return true;
		}
		if (s.state == QUEST_READY)
		{
			CompleteQuest(q, npcIdx);
			m_Dialogue.StartLine(n.id, L"", Color(), "happy", d.done);
			return true;
		}
		if (s.state == QUEST_ACTIVE)
		{
			std::wstring line = d.progress;
			const std::wstring::size_type a = line.find(L"{done}");
			if (a != std::wstring::npos)
				line.replace(a, 6, std::to_wstring(d.kind == "bring" ? std::min(d.count, m_P.Count(d.target)) : s.progress));
			const std::wstring::size_type b = line.find(L"{count}");
			if (b != std::wstring::npos)
				line.replace(b, 7, std::to_wstring(d.count));
			m_Dialogue.StartLine(n.id, L"", Color(), "normal", line, followNode);
			return true;
		}
	}
	for (int q = 0; q < Q; ++q)
	{
		const QuestDef& d = m_Def.quests[q];
		if (d.giver != n.id || !QuestAvailable(q))
			continue;
		DialogueNode dn;
		dn.speaker = n.id;
		dn.face = "normal";
		dn.text = d.offer;
		std::wstring reward = L"맡겠습니다";
		if (d.gold > 0)
			reward += L"  (보수 " + std::to_wstring(d.gold) + L" G)";
		dn.choices.push_back({ "quest", 0, reward, "", "quest:accept:" + std::to_string(q) });
		dn.choices.push_back({ "close", 0, L"지금은 어렵겠어요.", "", "quest:later" });
		m_Dialogue.StartNode(dn);
		return true;
	}
	return false;
}
