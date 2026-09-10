#include "stdafx.h"
#include "Game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <direct.h>
#include <iostream>

namespace
{
	const float HW = 32.f;                 // iso tile half width (px)
	const float HH = 16.f;                 // iso tile half height (px)
	const float SCREEN_SPEED = 140.f;      // player walk speed, px/s horizontally on screen
	const float VERTICAL_FACTOR = 0.62f;   // up/down feel slower on screen, like real depth
	const float TALK_RANGE = 1.8f;
	const float CHAR_RADIUS = 0.3f;
	const float TYPE_SPEED = 40.f;         // typewriter chars per second
	const float NPC_SPEED = 1.4f;
	const Color WORLD_TINT(1.0f, 0.98f, 0.93f, 1.f);
	const Color GOLD = Color::Rgb(246, 206, 120);
	const Color INK = Color::Rgb(244, 240, 230);

	struct SpeakerInfo
	{
		const char* id;
		const wchar_t* name;
		const wchar_t* shortName;
		const char* portrait;
		Color plate;
	};

	const SpeakerInfo SPEAKERS[] = {
		{ "elder", L"이장 박정만", L"이장님", "elder", Color::Rgb(66, 104, 156) },
		{ "sohee", L"한소희", L"소희", "sohee", Color::Rgb(70, 136, 98) },
		{ "deokbae", L"김덕배", L"덕배", "deokbae", Color::Rgb(162, 110, 52) },
		{ "sunja", L"정순자 할머니", L"순자 할머니", "sunja", Color::Rgb(196, 98, 138) },
		{ "kid", L"동네 꼬마 민준", L"민준", "", Color::Rgb(200, 84, 66) },
		{ "woman", L"이웃 주민 지영", L"지영", "", Color::Rgb(108, 88, 152) },
		{ "man", L"우체부 박씨", L"박씨", "", Color::Rgb(80, 124, 92) },
	};

	const SpeakerInfo* FindSpeaker(const std::string& id)
	{
		for (const SpeakerInfo& s : SPEAKERS)
			if (id == s.id)
				return &s;
		return nullptr;
	}

	const char* TARGETS[] = { "sohee", "deokbae", "sunja" };
	const wchar_t* TARGET_LABELS[] = { L"잡화점 · 한소희", L"동쪽 밭 · 김덕배", L"연못 정자 · 정순자 할머니" };

	float Clamp01(float t) { return t < 0.f ? 0.f : (t > 1.f ? 1.f : t); }
	float EaseOut(float t) { t = Clamp01(t); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }
	Color Fade(const Color& c, float a) { return Color(c.r, c.g, c.b, c.a * a); }
	Color Lighten(const Color& c, float t) { return Color(c.r + (1 - c.r) * t, c.g + (1 - c.g) * t, c.b + (1 - c.b) * t, c.a); }

	Facing FacingFromScreen(float sx, float sy)
	{
		if (std::fabs(sx) > std::fabs(sy))
			return sx < 0.f ? Facing::Left : Facing::Right;
		return sy < 0.f ? Facing::Up : Facing::Down;
	}

	int ViewIndex(Facing f)
	{
		return f == Facing::Down ? 0 : (f == Facing::Up ? 1 : 2);
	}

	const wchar_t* ToneLabel(const std::string& tone)
	{
		if (tone == "friendly") return L"다정하게";
		if (tone == "polite") return L"예의 바르게";
		return L"무뚝뚝하게";
	}

	Color ToneColor(const std::string& tone)
	{
		if (tone == "friendly") return Color::Rgb(226, 104, 132);
		if (tone == "polite") return Color::Rgb(86, 136, 206);
		return Color::Rgb(122, 124, 138);
	}

	// Vertically centers a single line of text inside a box.
	float TextTop(const Font& f, float boxY, float boxH)
	{
		return boxY + (boxH - f.PixelHeight() * 1.34f) * 0.5f;
	}

	PanelStyle DarkPanel()
	{
		PanelStyle s;
		s.radius = 14.f;
		s.fillTop = Color(0.10f, 0.11f, 0.17f, 0.86f);
		s.fillBottom = Color(0.06f, 0.07f, 0.11f, 0.90f);
		s.border = Color(0.95f, 0.82f, 0.55f, 0.35f);
		s.borderWidth = 1.5f;
		s.shadow = Color(0.f, 0.f, 0.f, 0.35f);
		s.shadowSize = 10.f;
		s.shadowOffsetY = 4.f;
		s.highlight = 0.06f;
		return s;
	}
}

// ---------------------------------------------------------------------------
// setup
// ---------------------------------------------------------------------------
Game::Game(Renderer* renderer)
	: m_R(renderer), m_Rng(1234u)
{
	bool ok = m_Atlas.Load(renderer, "./Assets/atlas.png", "./Assets/atlas.txt");
	ok = m_Portraits.Load(renderer, "./Assets/portraits.png", "./Assets/portraits.txt") && ok;
	ok = m_Dialogues.Load("./Assets/dialogue.txt") && ok;

	m_Grass = renderer->LoadTexture("./Assets/tex_grass.png", true, true);
	m_Dirt = renderer->LoadTexture("./Assets/tex_dirt.png", true, true);
	m_Stone = renderer->LoadTexture("./Assets/tex_stone.png", true, true);
	m_Farm = renderer->LoadTexture("./Assets/tex_farm.png", true, true);
	m_Sand = renderer->LoadTexture("./Assets/tex_sand.png", true, true);
	m_Noise = renderer->LoadTexture("./Assets/tex_noise.png", true, true);

	ok = m_Text.Create(renderer, L"Malgun Gothic", 23, false) && ok;
	ok = m_TextBold.Create(renderer, L"Malgun Gothic", 23, true) && ok;
	ok = m_Small.Create(renderer, L"Malgun Gothic", 17, false) && ok;
	ok = m_SmallBold.Create(renderer, L"Malgun Gothic", 17, true) && ok;
	ok = m_Title.Create(renderer, L"Malgun Gothic", 46, true) && ok;

	// soft round dot used for particles, minimap markers and glows
	std::vector<unsigned char> dot(32 * 32 * 4);
	for (int y = 0; y < 32; ++y)
	{
		for (int x = 0; x < 32; ++x)
		{
			const float dx = (x + 0.5f - 16.f) / 16.f, dy = (y + 0.5f - 16.f) / 16.f;
			const float a = Clamp01(1.f - std::sqrt(dx * dx + dy * dy));
			const unsigned char v = (unsigned char)(std::pow(a, 0.8f) * 255.f);
			unsigned char* p = &dot[(y * 32 + x) * 4];
			p[0] = p[1] = p[2] = p[3] = v;
		}
	}
	m_Dot = renderer->CreateTexture(32, 32, dot.data(), false, true);

	m_Shadow = m_Atlas.Get("shadow");
	m_MarkQuest = m_Atlas.Get("marker_quest");
	m_MarkReturn = m_Atlas.Get("marker_return");
	m_Heart = m_Atlas.Get("heart");
	m_HeartEmpty = m_Atlas.Get("heart_empty");

	m_Chars.reserve(16);
	AddCharacter("player", 20.f, 83.f, Facing::Right);
	AddCharacter("elder", 60.8f, 55.4f, Facing::Down);
	m_Chars[AddCharacter("sohee", 72.3f, 50.6f, Facing::Down)].questTarget = true;
	m_Chars[AddCharacter("deokbae", 86.6f, 57.9f, Facing::Down)].questTarget = true;
	m_Chars[AddCharacter("sunja", 60.6f, 85.8f, Facing::Down)].questTarget = true;

	std::vector<Vec2> reserved;
	for (const Character& c : m_Chars)
		reserved.push_back({ c.x, c.y });
	m_World.Build(renderer, m_Atlas, reserved);

	struct Walker { const char* id; int road; int index; };
	const Walker walkers[] = { { "kid", 0, 3 }, { "woman", 4, 1 }, { "man", 1, 2 } };
	for (const Walker& w : walkers)
	{
		const Vec2 p = m_World.Roads()[w.road][w.index];
		Character& c = m_Chars[AddCharacter(w.id, p.x, p.y, Facing::Down)];
		c.ambient = true;
		c.road = w.road;
		c.roadIndex = w.index;
	}

	std::uniform_real_distribution<float> uni(0.f, 1.f);
	for (int i = 0; i < 70; ++i)
	{
		Particle p;
		p.x = uni(m_Rng) * 1280.f;
		p.y = uni(m_Rng) * 720.f;
		p.vx = 8.f + uni(m_Rng) * 16.f;
		p.vy = 4.f + uni(m_Rng) * 9.f;
		p.phase = uni(m_Rng) * 6.28f;
		p.size = 2.f + uni(m_Rng) * 2.6f;
		p.color = uni(m_Rng) < 0.4f ? Color(1.f, 0.80f, 0.87f, 0.85f) : Color(1.f, 0.97f, 0.84f, 0.7f);
		m_Particles.push_back(p);
	}

	UpdateCamera(0.f, true);
	m_Ready = ok && m_Grass.id && m_Noise.id;
}

int Game::AddCharacter(const std::string& id, float x, float y, Facing f)
{
	Character c;
	c.id = id;
	c.x = x;
	c.y = y;
	c.facing = c.homeFacing = f;
	const char* views[3] = { "down", "up", "side" };
	for (int v = 0; v < 3; ++v)
		for (int i = 0; i < 5; ++i)
			c.frames[v][i] = m_Atlas.Get(id + "_" + views[v] + "_" + std::to_string(i));
	m_Chars.push_back(c);
	return (int)m_Chars.size() - 1;
}

int Game::FindCharacter(const std::string& id) const
{
	for (size_t i = 0; i < m_Chars.size(); ++i)
		if (m_Chars[i].id == id)
			return (int)i;
	return -1;
}

float Game::Rand01()
{
	return std::uniform_real_distribution<float>(0.f, 1.f)(m_Rng);
}

// ---------------------------------------------------------------------------
// update
// ---------------------------------------------------------------------------
void Game::Update(float dt)
{
	m_Input.Poll();
	m_Time += dt;

	if (m_Input.Pressed(Input::Screenshot))
	{
		_mkdir("screenshots");
		char buf[64];
		sprintf_s(buf, "screenshots/shot_%03d.png", m_ShotIndex++);
		m_ScreenshotPath = buf;
	}

	m_Fade = std::max(0.f, m_Fade - dt / 1.4f);
	if (!m_IntroStarted)
	{
		m_IntroDelay -= dt;
		if (m_IntroDelay <= 0.f)
		{
			m_IntroStarted = true;
			StartDialogue("intro_1", -1);
		}
	}

	switch (m_Mode)
	{
	case Mode::Explore:
		m_ExploreT += dt;
		UpdatePlayer(dt);
		if (m_Input.Pressed(Input::Confirm))
		{
			const int n = NearestTalkable();
			if (n >= 0)
				StartTalk(n);
		}
		break;
	case Mode::Dialogue:
		m_Chars[0].moving = false;
		UpdateDialogue(dt);
		break;
	case Mode::Summary:
		m_Chars[0].moving = false;
		m_SummaryT += dt;
		if (m_SummaryT > 0.8f && m_Input.Pressed(Input::Confirm))
			m_Mode = Mode::Explore;
		break;
	}

	UpdateNpcs(dt);
	const float oldX = m_CamX, oldY = m_CamY;
	UpdateCamera(dt, false);
	UpdateParticles(dt, m_CamX - oldX, m_CamY - oldY);

	for (Toast& t : m_Toasts)
		t.t += dt;
	m_Toasts.erase(std::remove_if(m_Toasts.begin(), m_Toasts.end(), [](const Toast& t) { return t.t > 3.8f; }), m_Toasts.end());
	if (m_TitleT >= 0.f)
	{
		m_TitleT += dt;
		if (m_TitleT > 5.f)
			m_TitleT = -1.f;
	}
}

void Game::UpdatePlayer(float dt)
{
	Character& p = m_Chars[0];
	float sx = 0.f, sy = 0.f;
	if (m_Input.Held(Input::Left)) sx -= 1.f;
	if (m_Input.Held(Input::Right)) sx += 1.f;
	if (m_Input.Held(Input::Up)) sy -= 1.f;
	if (m_Input.Held(Input::Down)) sy += 1.f;

	p.moving = sx != 0.f || sy != 0.f;
	if (!p.moving)
	{
		p.animTime = 0.f;
		return;
	}
	// Movement is screen-aligned (W = straight up on screen, W+A = up-left diagonal),
	// then converted back into world axes for collision.
	const float len = std::sqrt(sx * sx + sy * sy);
	const float vx = sx / len * SCREEN_SPEED;
	const float vy = sy / len * SCREEN_SPEED * VERTICAL_FACTOR;
	const float dwx = (vx / HW + vy / HH) * 0.5f * dt;
	const float dwy = (vy / HH - vx / HW) * 0.5f * dt;
	MoveCharacter(p, dwx, dwy);
	p.facing = sx != 0.f ? (sx < 0.f ? Facing::Left : Facing::Right) : (sy < 0.f ? Facing::Up : Facing::Down);
	p.animTime += dt;
}

bool Game::HitsCharacter(const Character& self, float x, float y) const
{
	for (const Character& c : m_Chars)
	{
		if (&c == &self)
			continue;
		const float dx = c.x - x, dy = c.y - y;
		if (dx * dx + dy * dy < 0.6f * 0.6f)
			return true;
	}
	return false;
}

void Game::MoveCharacter(Character& c, float dx, float dy)
{
	auto blocked = [&](float x, float y) { return m_World.Blocked(x, y, CHAR_RADIUS) || HitsCharacter(c, x, y); };
	if (!blocked(c.x + dx, c.y + dy))
	{
		c.x += dx;
		c.y += dy;
	}
	else if (!blocked(c.x + dx, c.y))
		c.x += dx;
	else if (!blocked(c.x, c.y + dy))
		c.y += dy;
}

int Game::NearestTalkable() const
{
	const Character& p = m_Chars[0];
	int best = -1;
	float bestD = TALK_RANGE * TALK_RANGE;
	for (size_t i = 1; i < m_Chars.size(); ++i)
	{
		const float dx = m_Chars[i].x - p.x, dy = m_Chars[i].y - p.y;
		const float d = dx * dx + dy * dy;
		if (d < bestD)
		{
			bestD = d;
			best = (int)i;
		}
	}
	return best;
}

void Game::UpdateNpcs(float dt)
{
	const Character& p = m_Chars[0];
	for (size_t i = 1; i < m_Chars.size(); ++i)
	{
		Character& c = m_Chars[i];
		if (m_Mode == Mode::Dialogue && m_Dlg.npc == (int)i)
		{
			c.moving = false;
			continue;
		}
		if (!c.ambient)
		{
			// stationary neighbours turn toward a player who comes close
			const float dx = p.x - c.x, dy = p.y - c.y;
			c.facing = dx * dx + dy * dy < 16.f ? FacingFromScreen((dx - dy) * HW, (dx + dy) * HH) : c.homeFacing;
			continue;
		}
		if (c.idle > 0.f)
		{
			c.idle -= dt;
			c.moving = false;
			c.animTime = 0.f;
			continue;
		}
		const std::vector<Vec2>& road = m_World.Roads()[c.road];
		const Vec2 target = road[c.roadIndex];
		const float dx = target.x - c.x, dy = target.y - c.y;
		const float dist = std::sqrt(dx * dx + dy * dy);
		if (dist < 0.08f)
		{
			int next = c.roadIndex + c.roadDir;
			if (next < 0 || next >= (int)road.size())
			{
				c.roadDir = -c.roadDir;
				next = c.roadIndex + c.roadDir;
			}
			c.roadIndex = next;
			if (Rand01() < 0.45f)
				c.idle = 1.5f + Rand01() * 3.f;
			continue;
		}
		const float step = std::min(dist, NPC_SPEED * dt);
		const float mx = dx / dist * step, my = dy / dist * step;
		const float px = c.x + mx - p.x, py = c.y + my - p.y;
		if (px * px + py * py < 0.8f * 0.8f)
		{
			// wait politely for the player to step aside
			c.moving = false;
			c.animTime = 0.f;
			c.facing = FacingFromScreen((-px + py) * HW * -1.f, (-px - py) * HH);
			continue;
		}
		c.x += mx;
		c.y += my;
		c.moving = true;
		c.animTime += dt;
		c.facing = FacingFromScreen((mx - my) * HW, (mx + my) * HH);
	}
}

void Game::UpdateCamera(float dt, bool snap)
{
	const Character& p = m_Chars[0];
	const float tx = (p.x - p.y) * HW;
	const float ty = (p.x + p.y) * HH - 36.f;
	if (snap)
	{
		m_CamX = tx;
		m_CamY = ty;
		return;
	}
	const float k = 1.f - std::exp(-dt * 5.f);
	m_CamX += (tx - m_CamX) * k;
	m_CamY += (ty - m_CamY) * k;
}

void Game::UpdateParticles(float dt, float dcx, float dcy)
{
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	for (Particle& p : m_Particles)
	{
		p.x += (p.vx + std::sin(m_Time * 1.3f + p.phase) * 10.f) * dt - dcx * 0.35f;
		p.y += (p.vy + std::cos(m_Time * 0.9f + p.phase) * 5.f) * dt - dcy * 0.35f;
		if (p.x > W + 20.f) p.x -= W + 40.f;
		if (p.x < -20.f) p.x += W + 40.f;
		if (p.y > H + 20.f) p.y -= H + 40.f;
		if (p.y < -20.f) p.y += H + 40.f;
	}
}

// ---------------------------------------------------------------------------
// dialogue
// ---------------------------------------------------------------------------
void Game::StartTalk(int npc)
{
	Character& c = m_Chars[npc];
	Character& p = m_Chars[0];
	const float dx = p.x - c.x, dy = p.y - c.y;
	c.facing = FacingFromScreen((dx - dy) * HW, (dx + dy) * HH);
	p.facing = FacingFromScreen(-(dx - dy) * HW, -(dx + dy) * HH);
	c.moving = false;
	p.moving = false;

	std::string node;
	if (c.id == "elder")
		node = m_Stage == 0 ? "elder_intro" : (m_Stage == 1 ? "elder_waiting" : (m_Stage == 2 ? "elder_finish" : "elder_after"));
	else if (c.questTarget)
		node = m_Stage == 0 ? c.id + "_early" : (!c.greeted ? c.id + "_greet" : c.id + "_again_" + (c.tone.empty() ? "polite" : c.tone));
	else
		node = c.id + "_bark" + std::to_string(1 + (c.barkIndex++ % 3));
	StartDialogue(node, npc);
}

void Game::StartDialogue(const std::string& nodeId, int npc)
{
	const DialogueNode* node = m_Dialogues.Find(nodeId);
	if (!node)
	{
		std::cout << "Missing dialogue node: " << nodeId << "\n";
		return;
	}
	m_Mode = Mode::Dialogue;
	m_Dlg = DialogueState();
	m_Dlg.npc = npc;
	ShowNode(node);
}

float Game::DialogueTextX(bool portrait) const
{
	return 48.f + (portrait ? 330.f : 44.f);
}

float Game::DialogueTextWidth(bool portrait) const
{
	return (m_R->Width() - 48.f - 44.f) - DialogueTextX(portrait);
}

void Game::ShowNode(const DialogueNode* node)
{
	if (!node)
	{
		EndDialogue();
		return;
	}
	DialogueState& d = m_Dlg;
	d.node = node;
	d.reveal = 0.f;
	d.choice = 0;
	d.choiceAnim = 0.f;
	d.choiceShowT = 0.f;
	d.nodeT = 0.f;

	d.text = node->text;
	const size_t pos = d.text.find(L"{summary}");
	if (pos != std::wstring::npos)
		d.text.replace(pos, 9, BuildSummary());

	const SpeakerInfo* sp = FindSpeaker(node->speaker);
	const std::string portrait = (sp && sp->portrait[0]) ? sp->portrait : "";
	const std::string key = portrait.empty() ? "" : portrait + "_" + node->face;
	const std::string prevSpeaker = d.portraitKey.substr(0, d.portraitKey.find('_'));
	if (portrait != prevSpeaker)
		d.portraitT = 0.f; // a new speaker slides in; a changed expression just swaps
	d.portraitKey = key;

	d.lines = m_Text.Wrap(d.text, DialogueTextWidth(!key.empty()));
	d.total = 0;
	for (const std::wstring& l : d.lines)
		d.total += (int)l.size();

	const int speakerIdx = FindCharacter(node->speaker);
	if (!node->memory.empty() && speakerIdx >= 0)
	{
		Character& c = m_Chars[speakerIdx];
		if (std::find(c.memories.begin(), c.memories.end(), node->memory) == c.memories.end())
		{
			c.memories.push_back(node->memory);
			PushToast(std::wstring(sp ? sp->shortName : L"") + L"의 기억에 남았습니다 : 「" + node->memory + L"」",
				Color::Rgb(120, 170, 236), false);
		}
	}
	for (const std::string& a : node->actions)
		RunAction(a, speakerIdx);
}

void Game::UpdateDialogue(float dt)
{
	DialogueState& d = m_Dlg;
	d.nodeT += dt;
	d.boxT += dt;
	d.portraitT += dt;
	if (d.reveal < d.total)
		d.reveal = std::min((float)d.total, d.reveal + dt * TYPE_SPEED);
	const bool done = d.reveal >= d.total;
	const int n = (int)d.node->choices.size();
	if (done && n > 0)
	{
		d.choiceShowT += dt;
		d.choiceAnim += dt;
		if (m_Input.Pressed(Input::Up))
		{
			d.choice = (d.choice + n - 1) % n;
			d.choiceAnim = 0.f;
		}
		if (m_Input.Pressed(Input::Down))
		{
			d.choice = (d.choice + 1) % n;
			d.choiceAnim = 0.f;
		}
	}
	if (m_Input.Pressed(Input::Confirm) && d.nodeT > 0.12f)
	{
		if (!done)
			d.reveal = (float)d.total;
		else if (n > 0)
		{
			if (d.choiceShowT > 0.25f)
				Choose(d.node->choices[d.choice]);
		}
		else if (!d.node->next.empty())
			ShowNode(m_Dialogues.Find(d.node->next));
		else
			EndDialogue();
	}
}

void Game::Choose(const DialogueChoice& c)
{
	if (m_Dlg.npc >= 0)
	{
		Character& npc = m_Chars[m_Dlg.npc];
		npc.affinity += c.affinity;
		if (npc.tone.empty())
			npc.tone = c.tone;
		const SpeakerInfo* sp = FindSpeaker(npc.id);
		const std::wstring amount = (c.affinity >= 0 ? L"+" : L"") + std::to_wstring(c.affinity);
		PushToast(std::wstring(sp ? sp->name : L"") + L"  호감도 " + amount,
			c.affinity >= 0 ? Color::Rgb(236, 110, 140) : Color::Rgb(130, 130, 146), true);
	}
	ShowNode(m_Dialogues.Find(c.next));
}

void Game::RunAction(const std::string& action, int npc)
{
	if (action == "start_quest")
	{
		m_Stage = 1;
		PushToast(L"새 목표 : 이웃 세 사람에게 인사하기", GOLD, false);
	}
	else if (action == "greet" && npc >= 0 && !m_Chars[npc].greeted)
	{
		m_Chars[npc].greeted = true;
		++m_GreetedCount;
		if (m_GreetedCount >= 3 && m_Stage == 1)
		{
			m_Stage = 2;
			PushToast(L"모든 이웃과 인사를 나눴습니다! 이장님께 돌아가세요", GOLD, false);
		}
	}
	else if (action == "finish_tutorial")
	{
		m_Stage = 3;
		m_PendingSummary = true;
	}
}

void Game::EndDialogue()
{
	const bool wasIntro = m_Dlg.node && m_Dlg.node->id.compare(0, 5, "intro") == 0;
	m_Dlg = DialogueState();
	if (m_PendingSummary)
	{
		m_PendingSummary = false;
		m_SummaryT = 0.f;
		m_Mode = Mode::Summary;
	}
	else
		m_Mode = Mode::Explore;
	if (wasIntro)
	{
		m_TitleT = 0.f;
		PushToast(L"새 목표 : 광장의 이장님께 인사드리기", GOLD, false);
	}
}

std::wstring Game::BuildSummary() const
{
	std::vector<const wchar_t*> cold;
	int friendly = 0;
	for (const char* id : TARGETS)
	{
		const int idx = FindCharacter(id);
		if (idx < 0)
			continue;
		if (m_Chars[idx].tone == "cold")
			cold.push_back(FindSpeaker(id)->shortName);
		else if (m_Chars[idx].tone == "friendly")
			++friendly;
	}
	if (cold.empty())
	{
		if (friendly == 3)
			return L"소희도, 덕배도, 순자 할머니도 다들 자네 칭찬뿐이더구먼. 벌써 마을 인기인이야!";
		return L"다들 자네가 예의 바르고 성실해 보인다더군. 시작이 아주 좋아!";
	}
	std::wstring who;
	if (cold.size() == 1)
		who = std::wstring(cold[0]) + L"는";
	else if (cold.size() == 2)
		who = std::wstring(cold[0]) + L"랑 " + cold[1] + L"는";
	else
		who = L"세 사람 모두";
	return who + L" 자네가 조금 쌀쌀맞았다고 서운해하는 눈치더구먼. 시골 인심은 한 번에 쌓이는 게 아니니 천천히 다가가 보게.";
}

void Game::PushToast(const std::wstring& text, const Color& accent, bool heart)
{
	Toast t;
	t.text = text;
	t.accent = accent;
	t.heart = heart;
	m_Toasts.push_back(t);
	if (m_Toasts.size() > 4)
		m_Toasts.erase(m_Toasts.begin());
}

// ---------------------------------------------------------------------------
// debug scenes (used by --shot to capture screenshots without input)
// ---------------------------------------------------------------------------
void Game::SetupDebugScene(int scene)
{
	Character& p = m_Chars[0];
	m_Fade = 0.f;
	if (scene == 0)
	{
		m_IntroDelay = 0.f;
		return;
	}
	m_IntroStarted = true;
	m_Mode = Mode::Explore;
	m_Dlg = DialogueState();
	switch (scene)
	{
	case 1: // plaza
		p.x = 58.5f; p.y = 58.2f; p.facing = Facing::Up;
		m_TitleT = 1.5f;
		break;
	case 2: // choice dialogue at the shop
		m_Stage = 1;
		p.x = 71.6f; p.y = 52.2f; p.facing = Facing::Up;
		StartDialogue("sohee_greet2", FindCharacter("sohee"));
		m_Dlg.reveal = (float)m_Dlg.total;
		m_Dlg.choiceShowT = 1.f;
		m_Dlg.portraitT = 1.f;
		m_Dlg.boxT = 1.f;
		break;
	case 3: // farm
		m_Stage = 1;
		p.x = 86.f; p.y = 55.2f; p.facing = Facing::Right;
		break;
	case 4: // pond & pavilion
		m_Stage = 1;
		p.x = 62.f; p.y = 87.5f; p.facing = Facing::Left;
		break;
	case 5: // tutorial summary
	{
		m_Stage = 3;
		const char* ids[] = { "elder", "sohee", "deokbae", "sunja" };
		const std::string tones[] = { "friendly", "friendly", "polite", "cold" };
		const int aff[] = { 12, 15, 10, -10 };
		const wchar_t* mem[] = { L"첫 만남에 밝게 인사해 준 청년", L"가게를 예쁘다고 칭찬해 준 사람", L"모르는 걸 솔직하게 인정한 청년", L"걱정을 귀찮아하던 총각" };
		for (int i = 0; i < 4; ++i)
		{
			Character& c = m_Chars[FindCharacter(ids[i])];
			c.tone = tones[i];
			c.affinity = aff[i];
			c.greeted = true;
			c.memories.push_back(mem[i]);
		}
		m_Mode = Mode::Summary;
		m_SummaryT = 2.f;
		break;
	}
	default: // bus stop after the intro
		m_TitleT = 1.2f;
		break;
	}
	UpdateCamera(0.f, true);
}

// ---------------------------------------------------------------------------
// rendering
// ---------------------------------------------------------------------------
void Game::WorldToScreen(float wx, float wy, float& sx, float& sy) const
{
	sx = (wx - wy) * HW - std::round(m_CamX) + m_R->Width() * 0.5f;
	sy = (wx + wy) * HH - std::round(m_CamY) + m_R->Height() * 0.5f;
}

void Game::Render()
{
	m_R->BeginFrame(Color(0.16f, 0.24f, 0.18f));

	GroundParams gp;
	gp.camX = std::round(m_CamX);
	gp.camY = std::round(m_CamY);
	gp.worldSize = (float)World::SIZE;
	gp.time = m_Time;
	gp.mask = m_World.MaskTexture();
	gp.grass = m_Grass;
	gp.dirt = m_Dirt;
	gp.stone = m_Stone;
	gp.farm = m_Farm;
	gp.sand = m_Sand;
	gp.noise = m_Noise;
	m_R->DrawGround(gp);

	DrawWorld();
	DrawWorldUi();
	DrawParticles();
	DrawOverlays();

	if (m_Mode != Mode::Summary)
	{
		DrawObjectives();
		DrawMinimap();
		DrawToasts();
		if (m_Mode == Mode::Explore)
			DrawControls();
		DrawTitle();
	}
	if (m_Mode == Mode::Dialogue)
		DrawDialogue();
	if (m_Mode == Mode::Summary)
		DrawSummary();
	if (m_Fade > 0.f)
		m_R->DrawRect(0.f, 0.f, (float)m_R->Width(), (float)m_R->Height(), Color(0.02f, 0.02f, 0.04f, m_Fade));
	m_R->Flush();

	if (!m_ScreenshotPath.empty())
	{
		if (m_R->SaveScreenshot(m_ScreenshotPath))
			PushToast(L"스크린샷을 저장했습니다", Color::Rgb(120, 200, 150), false);
		m_ScreenshotPath.clear();
	}
}

namespace
{
	// Painter's-order fix for characters next to multi-tile buildings: plain x+y
	// sorting misplaces a character standing beside a long wall.
	bool InFrontOfBox(float px, float py, const WorldObject& o)
	{
		const float x0 = o.x - o.hx, x1 = o.x + o.hx, y0 = o.y - o.hy, y1 = o.y + o.hy;
		if (px >= x1 - 0.05f && py >= y0 - 0.3f)
			return true;
		return py >= y1 - 0.05f && px >= x0 - 0.3f;
	}
}

void Game::DrawWorld()
{
	struct Item { float key; int kind; int index; float sx, sy; };
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	const std::vector<WorldObject>& objs = m_World.Objects();
	std::vector<Item> items;
	items.reserve(600);

	for (size_t i = 0; i < objs.size(); ++i)
	{
		const WorldObject& o = objs[i];
		if (!o.sprite)
			continue;
		float sx, sy;
		WorldToScreen(o.x, o.y, sx, sy);
		const float left = sx - o.sprite->ax, top = sy - o.sprite->ay;
		if (left > W + 8.f || top > H + 8.f || left + o.sprite->w < -8.f || top + o.sprite->h < -8.f)
			continue;
		if (o.flat)
			m_Atlas.Draw(m_R, o.sprite, sx, sy, WORLD_TINT, o.flip);
		else
			items.push_back({ o.x + o.y, 0, (int)i, sx, sy });
	}

	for (size_t i = 0; i < m_Chars.size(); ++i)
	{
		const Character& c = m_Chars[i];
		float sx, sy;
		WorldToScreen(c.x, c.y, sx, sy);
		if (sx < -80.f || sx > W + 80.f || sy < -20.f || sy > H + 140.f)
			continue;
		m_Atlas.Draw(m_R, m_Shadow, sx, sy, Color(1.f, 1.f, 1.f, 0.9f), false, 0.85f);
		Item it = { c.x + c.y, 1, (int)i, sx, sy };
		for (const Item& ob : items)
		{
			if (ob.kind != 0 || !objs[ob.index].building)
				continue;
			const WorldObject& b = objs[ob.index];
			const float bl = ob.sx - b.sprite->ax, bt = ob.sy - b.sprite->ay;
			if (sx + 30.f < bl || sx - 30.f > bl + b.sprite->w || sy < bt || sy - 110.f > bt + b.sprite->h)
				continue;
			const float bk = b.x + b.y;
			if (InFrontOfBox(c.x, c.y, b))
				it.key = std::max(it.key, bk + 0.001f);
			else
				it.key = std::min(it.key, bk - 0.001f);
		}
		items.push_back(it);
	}

	std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key < b.key; });

	// Anything drawn in front of the player that covers them turns see-through.
	float psx, psy;
	WorldToScreen(m_Chars[0].x, m_Chars[0].y, psx, psy);
	const float pl = psx - 24.f, pr = psx + 24.f, pt = psy - 100.f, pb = psy;
	bool playerDrawn = false;
	for (const Item& it : items)
	{
		if (it.kind == 0)
		{
			const WorldObject& o = objs[it.index];
			Color tint = WORLD_TINT;
			if (playerDrawn)
			{
				const float l = it.sx - o.sprite->ax, t = it.sy - o.sprite->ay;
				if (l < pr && l + o.sprite->w > pl && t < pb && t + o.sprite->h > pt)
					tint.a = 0.45f;
			}
			m_Atlas.Draw(m_R, o.sprite, it.sx, it.sy, tint, o.flip);
		}
		else
		{
			DrawCharacter(m_Chars[it.index], it.sx, it.sy);
			if (it.index == 0)
				playerDrawn = true;
		}
	}
}

void Game::DrawCharacter(const Character& c, float sx, float sy)
{
	const int view = ViewIndex(c.facing);
	const int frame = c.moving ? 1 + ((int)(c.animTime * 9.f)) % 4 : 0;
	m_Atlas.Draw(m_R, c.frames[view][frame], sx, sy, WORLD_TINT, c.facing == Facing::Right);
}

void Game::DrawWorldUi()
{
	if (m_Mode != Mode::Explore)
		return;
	const Character& p = m_Chars[0];
	const int near = NearestTalkable();
	for (size_t i = 1; i < m_Chars.size(); ++i)
	{
		const Character& c = m_Chars[i];
		float sx, sy;
		WorldToScreen(c.x, c.y, sx, sy);
		const SpeakerInfo* sp = FindSpeaker(c.id);

		const Sprite* mk = nullptr;
		if (c.id == "elder")
			mk = m_Stage == 0 ? m_MarkQuest : (m_Stage == 2 ? m_MarkReturn : nullptr);
		else if (c.questTarget && m_Stage == 1 && !c.greeted)
			mk = m_MarkQuest;
		const float bob = std::sin(m_Time * 3.f + (float)i) * 3.f;
		if (mk)
			m_Atlas.Draw(m_R, mk, sx, sy - 104.f + bob, Color(1.f, 1.f, 1.f, 1.f));

		const float dx = c.x - p.x, dy = c.y - p.y;
		const float d2 = dx * dx + dy * dy;
		if (sp && d2 < 64.f)
		{
			const float a = Clamp01((64.f - d2) / 24.f);
			const std::wstring& name = sp->name;
			const float w = m_SmallBold.Measure(name) + 20.f;
			const float y = sy - (mk ? 170.f : 128.f);
			PanelStyle st;
			st.radius = 11.f;
			st.fillTop = Fade(sp->plate, 0.9f);
			st.fillBottom = Fade(Color(sp->plate.r * 0.75f, sp->plate.g * 0.75f, sp->plate.b * 0.75f), 0.92f);
			st.border = Color(1.f, 1.f, 1.f, 0.35f);
			st.borderWidth = 1.f;
			st.shadowSize = 4.f;
			st.shadowOffsetY = 2.f;
			m_R->DrawPanel(std::floor(sx - w * 0.5f), y, w, 24.f, st, a);
			m_SmallBold.Draw(name, std::floor(sx - w * 0.5f) + 10.f, TextTop(m_SmallBold, y, 24.f), Fade(INK, a));
		}
		if ((int)i == near)
		{
			const float y = sy - 96.f;
			const float x = sx + 30.f;
			const std::wstring label = L"대화하기";
			const float kw = m_SmallBold.Measure(L"SPACE") + 18.f;
			const float w = kw + m_Small.Measure(label) + 30.f;
			PanelStyle pill = DarkPanel();
			pill.radius = 17.f;
			m_R->DrawPanel(x, y, w, 34.f, pill);
			DrawKeycap(L"SPACE", x + 6.f, y + 4.f, 1.f);
			m_Small.Draw(label, x + kw + 16.f, TextTop(m_Small, y, 34.f), INK);
		}
	}
}

void Game::DrawParticles()
{
	for (const Particle& p : m_Particles)
	{
		const float flicker = 0.75f + 0.25f * std::sin(m_Time * 2.f + p.phase * 3.f);
		m_R->DrawSprite(m_Dot, p.x - p.size, p.y - p.size * 0.7f, p.size * 2.f, p.size * 1.4f, 0.f, 0.f, 1.f, 1.f,
			Fade(p.color, flicker));
	}
}

void Game::DrawOverlays()
{
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	PanelStyle warm;
	warm.radius = 0.f;
	warm.fillTop = Color(1.f, 0.80f, 0.52f, 0.13f);
	warm.fillBottom = Color(1.f, 0.85f, 0.65f, 0.f);
	warm.shadow = Color(0.f, 0.f, 0.f, 0.f);
	m_R->DrawPanel(0.f, 0.f, W, H * 0.65f, warm);

	PanelStyle vig;
	vig.radius = 260.f;
	vig.fillTop = vig.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	vig.shadow = Color(0.06f, 0.03f, 0.08f, 0.55f);
	vig.shadowSize = 230.f;
	vig.shadowOffsetY = 0.f;
	vig.inverseShadow = true;
	m_R->DrawPanel(W * 0.12f, H * 0.14f, W * 0.76f, H * 0.72f, vig);
}

void Game::DrawTitle()
{
	if (m_TitleT < 0.f)
		return;
	const float a = Clamp01(m_TitleT / 0.8f) * Clamp01((5.f - m_TitleT) / 1.2f);
	const float W = (float)m_R->Width();
	const float y = 112.f - (1.f - EaseOut(m_TitleT / 1.2f)) * 12.f;
	const std::wstring title = L"햇살마을";
	const std::wstring sub = L"봄 · 오후 네 시 무렵";
	const float tw = m_Title.Measure(title);
	m_Title.DrawShadowed(title, W * 0.5f - tw * 0.5f, y, Fade(Color(1.f, 0.97f, 0.9f), a), Color(0.1f, 0.06f, 0.1f, 0.55f * a), 3.f);
	const float lineY = y + 76.f;
	const float sw = m_Small.Measure(sub);
	m_R->DrawRect(W * 0.5f - sw * 0.5f - 126.f, lineY, 110.f, 1.5f, Fade(GOLD, a * 0.8f));
	m_R->DrawRect(W * 0.5f + sw * 0.5f + 16.f, lineY, 110.f, 1.5f, Fade(GOLD, a * 0.8f));
	m_Small.DrawShadowed(sub, W * 0.5f - sw * 0.5f, lineY - 12.f, Fade(Color(1.f, 0.94f, 0.82f), a), Color(0.f, 0.f, 0.f, 0.5f * a), 2.f);
}

void Game::DrawObjectives()
{
	struct Line { std::wstring text; bool done; int indent; };
	std::vector<Line> lines;
	if (m_Stage == 0)
		lines.push_back({ L"광장의 이장님께 인사드리기", false, 0 });
	else
	{
		lines.push_back({ L"이장님께 인사드리기", true, 0 });
		lines.push_back({ L"이웃 세 사람과 인사하기  (" + std::to_wstring(m_GreetedCount) + L"/3)", m_Stage >= 2, 0 });
		for (int i = 0; i < 3; ++i)
		{
			const int idx = FindCharacter(TARGETS[i]);
			lines.push_back({ TARGET_LABELS[i], idx >= 0 && m_Chars[idx].greeted, 1 });
		}
		if (m_Stage >= 2)
			lines.push_back({ L"이장님께 돌아가 보고하기", m_Stage >= 3, 0 });
		if (m_Stage >= 3)
			lines.push_back({ L"튜토리얼 완료! 마을을 자유롭게 둘러보세요", true, 0 });
	}

	const float x = 24.f, y = 24.f, w = 384.f;
	const float h = 62.f + lines.size() * 28.f;
	m_R->DrawPanel(x, y, w, h, DarkPanel());

	PanelStyle chip;
	chip.radius = 9.f;
	chip.fillTop = Color::Rgb(250, 214, 132);
	chip.fillBottom = Color::Rgb(226, 170, 84);
	chip.shadow.a = 0.f;
	const std::wstring tag = L"튜토리얼";
	const float cw = m_SmallBold.Measure(tag) + 18.f;
	m_R->DrawPanel(x + 16.f, y + 15.f, cw, 24.f, chip);
	m_SmallBold.Draw(tag, x + 25.f, TextTop(m_SmallBold, y + 15.f, 24.f), Color::Rgb(70, 44, 22));
	m_SmallBold.Draw(L"새 이웃에게 인사하기", x + 26.f + cw, TextTop(m_SmallBold, y + 15.f, 24.f), INK);

	float ly = y + 52.f;
	for (const Line& l : lines)
	{
		const float lx = x + 20.f + l.indent * 22.f;
		const float box = l.indent ? 12.f : 16.f;
		PanelStyle cb;
		cb.radius = l.indent ? 6.f : 4.f;
		cb.fillTop = cb.fillBottom = l.done ? Color::Rgb(240, 196, 108) : Color(1.f, 1.f, 1.f, 0.04f);
		cb.border = l.done ? Color::Rgb(255, 232, 170) : Color(1.f, 1.f, 1.f, 0.55f);
		cb.borderWidth = 1.5f;
		cb.shadow.a = 0.f;
		m_R->DrawPanel(lx, ly + (24.f - box) * 0.5f, box, box, cb);
		Font& f = l.indent ? m_Small : m_Small;
		f.Draw(l.text, lx + box + 10.f, TextTop(f, ly, 24.f), l.done ? Color(0.68f, 0.70f, 0.74f) : INK);
		ly += 28.f;
	}
}

void Game::DrawMinimap()
{
	const float W = (float)m_R->Width();
	const float mw = 250.f, mh = 125.f;
	const float mx = W - mw - 34.f, my = 30.f;
	m_R->DrawPanel(mx - 14.f, my - 12.f, mw + 28.f, mh + 48.f, DarkPanel());

	const float xy[8] = { mx + mw * 0.5f, my, mx + mw, my + mh * 0.5f, mx + mw * 0.5f, my + mh, mx, my + mh * 0.5f };
	const float uv[8] = { 0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f };
	m_R->DrawQuad(m_World.MinimapTexture(), xy, uv, Color(1.f, 1.f, 1.f, 0.96f));

	const float S = (float)World::SIZE;
	auto toMini = [&](float wx, float wy, float& px, float& py) {
		px = mx + mw * 0.5f + (wx - wy) / S * mw * 0.5f;
		py = my + (wx + wy) / S * mh * 0.5f;
	};
	auto dot = [&](float wx, float wy, float size, const Color& c) {
		float px, py;
		toMini(wx, wy, px, py);
		m_R->DrawSprite(m_Dot, px - size - 1.5f, py - size - 1.5f, (size + 1.5f) * 2.f, (size + 1.5f) * 2.f, 0, 0, 1, 1, Color(0.1f, 0.08f, 0.12f, 0.9f));
		m_R->DrawSprite(m_Dot, px - size, py - size, size * 2.f, size * 2.f, 0, 0, 1, 1, c);
	};
	const float pulse = 4.f + std::sin(m_Time * 4.f) * 1.2f;
	for (size_t i = 1; i < m_Chars.size(); ++i)
	{
		const Character& c = m_Chars[i];
		const bool quest = (c.id == "elder" && (m_Stage == 0 || m_Stage == 2)) || (c.questTarget && m_Stage == 1 && !c.greeted);
		if (quest)
			dot(c.x, c.y, pulse, c.id == "elder" && m_Stage == 2 ? Color::Rgb(130, 210, 255) : GOLD);
	}
	dot(m_Chars[0].x, m_Chars[0].y, 4.5f, Color(1.f, 1.f, 1.f, 1.f));

	const std::wstring label = L"햇살마을";
	const float lw = m_SmallBold.Measure(label);
	m_SmallBold.Draw(label, mx + mw * 0.5f - lw * 0.5f, my + mh + 6.f, Fade(GOLD, 0.95f));
}

void Game::DrawToasts()
{
	const float W = (float)m_R->Width();
	float y = 196.f;
	for (const Toast& t : m_Toasts)
	{
		const float in = EaseOut(t.t / 0.3f);
		const float a = in * Clamp01((3.8f - t.t) / 0.5f);
		const float iconW = t.heart ? 26.f : 0.f;
		const float w = m_Small.Measure(t.text) + 40.f + iconW;
		const float x = W - 34.f - w + (1.f - in) * 40.f;
		PanelStyle st = DarkPanel();
		st.radius = 10.f;
		st.border = Fade(t.accent, 0.6f);
		m_R->DrawPanel(x, y, w, 38.f, st, a);
		m_R->DrawRect(x + 8.f, y + 9.f, 3.f, 20.f, Fade(t.accent, a));
		float tx = x + 20.f;
		if (t.heart)
		{
			m_Atlas.Draw(m_R, m_Heart, tx + 10.f, y + 19.f, Color(1.f, 1.f, 1.f, a));
			tx += iconW;
		}
		m_Small.Draw(t.text, tx, TextTop(m_Small, y, 38.f), Fade(INK, a));
		y += 46.f;
	}
}

float Game::DrawKeycap(const std::wstring& label, float x, float y, float opacity)
{
	const float w = m_SmallBold.Measure(label) + 18.f, h = 26.f;
	PanelStyle k;
	k.radius = 6.f;
	k.fillTop = Color(0.99f, 0.98f, 0.94f, 0.97f);
	k.fillBottom = Color(0.84f, 0.82f, 0.78f, 0.97f);
	k.border = Color(0.22f, 0.18f, 0.26f, 0.9f);
	k.borderWidth = 1.5f;
	k.shadow = Color(0.f, 0.f, 0.f, 0.4f);
	k.shadowSize = 1.5f;
	k.shadowOffsetY = 2.f;
	m_R->DrawPanel(x, y, w, h, k, opacity);
	m_SmallBold.Draw(label, x + 9.f, TextTop(m_SmallBold, y, h), Color(0.18f, 0.15f, 0.22f, opacity));
	return w;
}

void Game::DrawControls()
{
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	const float a = Clamp01(m_ExploreT / 0.6f) * 0.95f;
	const std::wstring move = L"이동", talk = L"대화";
	float w = 0.f;
	const wchar_t* keys[] = { L"W", L"A", L"S", L"D" };
	for (const wchar_t* k : keys)
		w += m_SmallBold.Measure(k) + 18.f + 4.f;
	w += m_Small.Measure(move) + 26.f + m_SmallBold.Measure(L"SPACE") + 18.f + 8.f + m_Small.Measure(talk) + 30.f;
	const float x = W - w - 30.f, y = H - 58.f;
	PanelStyle bg = DarkPanel();
	bg.radius = 19.f;
	m_R->DrawPanel(x, y, w, 38.f, bg, a);
	float cx = x + 12.f;
	for (const wchar_t* k : keys)
		cx += DrawKeycap(k, cx, y + 6.f, a) + 4.f;
	m_Small.Draw(move, cx + 6.f, TextTop(m_Small, y, 38.f), Fade(INK, a));
	cx += m_Small.Measure(move) + 26.f;
	cx += DrawKeycap(L"SPACE", cx, y + 6.f, a) + 8.f;
	m_Small.Draw(talk, cx, TextTop(m_Small, y, 38.f), Fade(INK, a));
}

void Game::DrawDialogue()
{
	const DialogueState& d = m_Dlg;
	if (!d.node)
		return;
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	const float px = 48.f, pw = W - 96.f, ph = 184.f;
	const float boxIn = EaseOut(d.boxT / 0.25f);
	const float py = H - ph - 26.f + (1.f - boxIn) * 30.f;
	const bool portrait = !d.portraitKey.empty();
	const SpeakerInfo* sp = FindSpeaker(d.node->speaker);

	PanelStyle dim;
	dim.radius = 0.f;
	dim.fillTop = Color(0.f, 0.f, 0.f, 0.f);
	dim.fillBottom = Color(0.02f, 0.02f, 0.05f, 0.6f);
	dim.shadow.a = 0.f;
	m_R->DrawPanel(0.f, H * 0.4f, W, H * 0.6f, dim, boxIn);

	if (portrait)
	{
		const Sprite* ps = m_Portraits.Get(d.portraitKey);
		const float e = EaseOut(d.portraitT / 0.3f);
		m_Portraits.Draw(m_R, ps, px + 190.f - (1.f - e) * 50.f, py + 66.f, Color(1.f, 1.f, 1.f, e * boxIn), false, 0.92f);
	}

	PanelStyle box;
	box.radius = 18.f;
	box.fillTop = Color(0.13f, 0.13f, 0.20f, 0.95f);
	box.fillBottom = Color(0.07f, 0.07f, 0.12f, 0.97f);
	box.border = Color(0.95f, 0.82f, 0.54f, 0.9f);
	box.borderWidth = 2.f;
	box.shadow = Color(0.f, 0.f, 0.f, 0.5f);
	box.shadowSize = 16.f;
	box.shadowOffsetY = 6.f;
	box.highlight = 0.07f;
	m_R->DrawPanel(px, py, pw, ph, box, boxIn);
	PanelStyle inner;
	inner.radius = 13.f;
	inner.fillTop = inner.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	inner.border = Color(1.f, 1.f, 1.f, 0.07f);
	inner.borderWidth = 1.f;
	inner.shadow.a = 0.f;
	m_R->DrawPanel(px + 6.f, py + 6.f, pw - 12.f, ph - 12.f, inner, boxIn);

	const float tx = DialogueTextX(portrait);
	if (sp)
	{
		const std::wstring name = sp->name;
		const float nw = m_TextBold.Measure(name) + 44.f;
		PanelStyle plate;
		plate.radius = 12.f;
		plate.fillTop = Lighten(sp->plate, 0.15f);
		plate.fillBottom = Color(sp->plate.r * 0.8f, sp->plate.g * 0.8f, sp->plate.b * 0.8f);
		plate.border = Color(1.f, 0.93f, 0.76f, 0.9f);
		plate.borderWidth = 2.f;
		plate.shadowSize = 6.f;
		plate.shadowOffsetY = 3.f;
		plate.highlight = 0.12f;
		m_R->DrawPanel(tx - 16.f, py - 22.f, nw, 44.f, plate, boxIn);
		m_TextBold.DrawShadowed(name, tx + 6.f, TextTop(m_TextBold, py - 22.f, 44.f), Fade(Color(1.f, 1.f, 1.f), boxIn),
			Color(0.f, 0.f, 0.f, 0.35f * boxIn), 2.f);
	}

	const Color textColor = sp ? INK : Color(0.93f, 0.90f, 0.80f);
	float ty = py + (sp ? 40.f : 34.f);
	int remaining = (int)d.reveal;
	for (const std::wstring& line : d.lines)
	{
		const int n = std::min(remaining, (int)line.size());
		if (n > 0)
			m_Text.DrawShadowed(line, tx, ty, Fade(textColor, boxIn), Color(0.f, 0.f, 0.f, 0.45f * boxIn), 2.f, n);
		remaining -= (int)line.size();
		ty += m_Text.LineHeight();
	}

	const bool done = d.reveal >= d.total;
	const int n = (int)d.node->choices.size();
	if (done && n == 0)
	{
		const float b = std::sin(m_Time * 5.f) * 3.f;
		m_TextBold.Draw(L"▼", px + pw - 52.f, py + ph - 46.f + b, GOLD);
	}
	if (done && n > 0)
	{
		const std::wstring hint = L"W/S 선택 · SPACE 결정";
		m_Small.Draw(hint, px + pw - 44.f - m_Small.Measure(hint), py + ph - 38.f, Color(0.75f, 0.74f, 0.72f, 0.9f));

		const float cw = 600.f, ch = 54.f, gap = 10.f;
		const float cx = W - 56.f - cw;
		const float cy0 = py - 40.f - n * (ch + gap);
		for (int i = 0; i < n; ++i)
		{
			const DialogueChoice& c = d.node->choices[i];
			const bool sel = i == d.choice;
			const float appear = EaseOut((d.choiceShowT - i * 0.06f) / 0.25f);
			if (appear <= 0.f)
				continue;
			const float slide = sel ? EaseOut(d.choiceAnim / 0.18f) * 14.f : 0.f;
			const float x = cx - slide + (1.f - appear) * 30.f;
			const float y = cy0 + i * (ch + gap);

			PanelStyle st;
			st.radius = 14.f;
			if (sel)
			{
				st.fillTop = Color::Rgb(255, 238, 190, 0.98f);
				st.fillBottom = Color::Rgb(244, 204, 124, 0.98f);
				st.border = Color::Rgb(150, 96, 38);
				st.borderWidth = 2.f;
				st.highlight = 0.25f;
			}
			else
			{
				st.fillTop = Color(0.13f, 0.13f, 0.20f, 0.90f);
				st.fillBottom = Color(0.08f, 0.08f, 0.13f, 0.92f);
				st.border = Color(1.f, 1.f, 1.f, 0.16f);
				st.borderWidth = 1.5f;
			}
			st.shadow = Color(0.f, 0.f, 0.f, 0.4f);
			st.shadowSize = 8.f;
			st.shadowOffsetY = 3.f;
			m_R->DrawPanel(x, y, cw, ch, st, appear);

			const std::wstring tone = ToneLabel(c.tone);
			const float tw = m_SmallBold.Measure(tone) + 20.f;
			PanelStyle chip;
			chip.radius = 13.f;
			const Color tc = ToneColor(c.tone);
			chip.fillTop = Lighten(tc, 0.1f);
			chip.fillBottom = tc;
			chip.shadow.a = 0.f;
			m_R->DrawPanel(x + 14.f, y + 14.f, tw, 26.f, chip, appear);
			m_SmallBold.Draw(tone, x + 24.f, TextTop(m_SmallBold, y + 14.f, 26.f), Color(1.f, 1.f, 1.f, appear));

			const Color ct = sel ? Color::Rgb(62, 38, 20) : INK;
			m_Text.Draw(c.text, x + 28.f + tw, TextTop(m_Text, y, ch), Fade(ct, appear));
			if (sel)
				m_TextBold.Draw(L"▶", x - 30.f, TextTop(m_TextBold, y, ch), Fade(GOLD, appear));
		}
	}
}

void Game::DrawSummary()
{
	const float W = (float)m_R->Width(), H = (float)m_R->Height();
	const float e = EaseOut(m_SummaryT / 0.45f);
	m_R->DrawRect(0.f, 0.f, W, H, Color(0.02f, 0.02f, 0.05f, 0.55f * e));

	const float pw = 820.f, ph = 524.f;
	const float px = std::floor((W - pw) * 0.5f), py = std::floor((H - ph) * 0.5f + (1.f - e) * 24.f);
	PanelStyle box = DarkPanel();
	box.radius = 22.f;
	box.border = Color(0.95f, 0.82f, 0.54f, 0.9f);
	box.borderWidth = 2.f;
	box.shadowSize = 22.f;
	box.shadow = Color(0.f, 0.f, 0.f, 0.55f);
	m_R->DrawPanel(px, py, pw, ph, box, e);

	const std::wstring title = L"튜토리얼 완료";
	const std::wstring sub = L"햇살마을 이웃들은 당신의 첫인사를 이렇게 기억합니다";
	m_Title.DrawShadowed(title, px + pw * 0.5f - m_Title.Measure(title) * 0.5f, py + 24.f, Fade(GOLD, e), Color(0.f, 0.f, 0.f, 0.5f * e), 3.f);
	m_Small.Draw(sub, px + pw * 0.5f - m_Small.Measure(sub) * 0.5f, py + 94.f, Fade(Color(0.85f, 0.83f, 0.8f), e));

	const char* ids[] = { "elder", "sohee", "deokbae", "sunja" };
	float ry = py + 134.f;
	for (int i = 0; i < 4; ++i)
	{
		const int idx = FindCharacter(ids[i]);
		if (idx < 0)
			continue;
		const Character& c = m_Chars[idx];
		const SpeakerInfo* sp = FindSpeaker(ids[i]);
		const float rowA = e * EaseOut((m_SummaryT - 0.25f - i * 0.12f) / 0.3f);
		PanelStyle row;
		row.radius = 14.f;
		row.fillTop = Color(1.f, 1.f, 1.f, 0.06f);
		row.fillBottom = Color(1.f, 1.f, 1.f, 0.03f);
		row.border = Color(1.f, 1.f, 1.f, 0.08f);
		row.borderWidth = 1.f;
		row.shadow.a = 0.f;
		m_R->DrawPanel(px + 30.f, ry, pw - 60.f, 72.f, row, rowA);

		const Sprite* ps = m_Portraits.Get(std::string(sp->portrait) + (c.tone == "cold" ? "_worried" : "_happy"));
		if (ps)
		{
			const float s = 0.19f, crop = 0.6f;
			PanelStyle frame;
			frame.radius = 12.f;
			frame.fillTop = Lighten(sp->plate, 0.2f);
			frame.fillBottom = sp->plate;
			frame.shadow.a = 0.f;
			m_R->DrawPanel(px + 42.f, ry + 8.f, 72.f, 56.f, frame, rowA);
			m_R->DrawSprite(*ps->tex, px + 44.f, ry + 8.f, ps->w * s, ps->h * crop * s,
				ps->u0, ps->v0, ps->u1, ps->v0 + (ps->v1 - ps->v0) * crop, Color(1.f, 1.f, 1.f, rowA));
		}
		m_TextBold.Draw(sp->name, px + 134.f, ry + 8.f, Fade(INK, rowA));
		const int hearts = std::max(0, std::min(5, (int)std::lround((c.affinity + 10) / 5.f)));
		for (int h = 0; h < 5; ++h)
			m_Atlas.Draw(m_R, h < hearts ? m_Heart : m_HeartEmpty, px + 144.f + h * 24.f, ry + 52.f, Color(1.f, 1.f, 1.f, rowA));
		const std::wstring memory = c.memories.empty() ? std::wstring(L"아직 특별한 기억이 없다") : L"「" + c.memories.back() + L"」";
		m_Small.Draw(memory, px + 320.f, ry + 42.f, Fade(Color(1.f, 0.9f, 0.74f), rowA));
		if (!c.tone.empty())
		{
			const std::wstring tone = ToneLabel(c.tone);
			const float tw = m_SmallBold.Measure(tone) + 18.f;
			PanelStyle chip;
			chip.radius = 11.f;
			chip.fillTop = chip.fillBottom = ToneColor(c.tone);
			chip.shadow.a = 0.f;
			m_R->DrawPanel(px + 320.f, ry + 10.f, tw, 22.f, chip, rowA);
			m_SmallBold.Draw(tone, px + 329.f, TextTop(m_SmallBold, ry + 10.f, 22.f), Color(1.f, 1.f, 1.f, rowA));
		}
		ry += 80.f;
	}

	if (m_SummaryT > 0.8f)
	{
		const float a = Clamp01((m_SummaryT - 0.8f) / 0.4f);
		const std::wstring label = L"계속 마을 둘러보기";
		const float kw = m_SmallBold.Measure(L"SPACE") + 18.f;
		const float total = kw + 10.f + m_Small.Measure(label);
		const float bx = px + pw * 0.5f - total * 0.5f;
		DrawKeycap(L"SPACE", bx, py + ph - 48.f, a);
		m_Small.Draw(label, bx + kw + 10.f, TextTop(m_Small, py + ph - 48.f, 26.f), Fade(INK, a));
	}
}
