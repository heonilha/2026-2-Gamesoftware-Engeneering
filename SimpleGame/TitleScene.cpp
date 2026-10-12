#include "stdafx.h"
#include "TitleScene.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "SaveData.h"
#include "Ui.h"

using namespace Ui;

namespace
{
	const float BTN_W = 360.f, BTN_H = 54.f, BTN_GAP = 14.f;

	// the extra "continue" button shifts the menu up so the description clears the key hints
	float MenuTop(float H, int count)
	{
		return H * 0.5f + 10.f - std::max(0, count - 3) * (BTN_H + BTN_GAP);
	}
}

TitleScene::TitleScene(GameContext& ctx, uint32_t seed)
	: Scene(ctx)
{
	const bool hasSave = SaveData::Exists();
	if (hasSave)
	{
		PlayerProgress saved;
		std::wstring label = L"이어하기";
		if (SaveData::Load(saved))
			label += L" · Lv." + std::to_wstring(saved.level);
		m_Menu.push_back({ label, L"저장된 캐릭터로 뒷산 사냥을 계속합니다.", SceneId::Continue });
	}
	m_Menu.push_back({ L"튜토리얼부터 시작", hasSave ? L"처음부터 새로 시작합니다. 기존 저장은 덮어씁니다." : L"햇살마을에 이사 와서 이웃들과 첫인사를 나눕니다.", SceneId::Tutorial });
	m_Menu.push_back({ L"레벨 1 · 뒷산 사냥터", hasSave ? L"레벨 1 캐릭터로 새로 사냥합니다. 기존 저장은 덮어씁니다." : L"매번 새로 생성되는 뒷산에서 몬스터를 사냥하고 스탯을 키웁니다.", SceneId::Field });
	m_Menu.push_back({ L"게임 종료", L"다음에 또 만나요!", SceneId::Quit });

	const FieldDef& f = ctx.rpg.Field();
	m_World.BuildField(ctx.r, ctx.atlas, seed, f.size, f.population, f.chests, m_Layout);
	WorldView::Follow(m_Cam, m_Layout.spawn.x, m_Layout.spawn.y, 0.f, true);
}

TitleScene::~TitleScene()
{
	m_World.Release(m_Ctx.r);
}

void TitleScene::Update(float dt)
{
	m_T += dt;
	m_SelectT += dt;
	// slow orbit around the camp
	const float a = m_T * 0.045f;
	WorldView::Follow(m_Cam, m_Layout.spawn.x + std::cos(a) * 7.f, m_Layout.spawn.y + std::sin(a) * 7.f, dt, false, 0.f);

	Input& in = m_Ctx.input;
	if (in.Pressed(Input::Up))
	{
		m_Selected = (m_Selected + (int)m_Menu.size() - 1) % (int)m_Menu.size();
		m_SelectT = 0.f;
	}
	if (in.Pressed(Input::Down))
	{
		m_Selected = (m_Selected + 1) % (int)m_Menu.size();
		m_SelectT = 0.f;
	}
	const float H = (float)m_Ctx.r->Height();
	const float x = 96.f, y0 = MenuTop(H, (int)m_Menu.size());
	for (int i = 0; i < (int)m_Menu.size(); ++i)
	{
		if (in.MouseInside() && Hit(in.MouseX(), in.MouseY(), x, y0 + i * (BTN_H + BTN_GAP), BTN_W, BTN_H))
		{
			if (in.MouseMoved() && m_Selected != i)
			{
				m_Selected = i;
				m_SelectT = 0.f;
			}
			if (in.Pressed(Input::MouseLeft))
				m_Request = m_Menu[i].target;
		}
	}
	if (m_T > 0.4f && in.Pressed(Input::Confirm))
		m_Request = m_Menu[m_Selected].target;
}

void TitleScene::Render()
{
	Renderer* r = m_Ctx.r;
	const float W = (float)r->Width(), H = (float)r->Height();
	r->BeginFrame(Color(0.1f, 0.14f, 0.1f));
	WorldView::DrawGround(m_Ctx, m_World, m_Cam, m_Ctx.forest, 0.28f);
	std::vector<WorldView::Actor> actors;
	WorldView::Actor fire;
	fire.wx = m_Layout.campfire.x;
	fire.wy = m_Layout.campfire.y;
	fire.depthBias = 0.02f;
	fire.draw = [this](float sx, float sy) { WorldView::DrawCampfireFlame(m_Ctx, sx, sy); };
	actors.push_back(fire);
	WorldView::DrawWorld(m_Ctx, m_World, m_Cam, actors, Color(1.f, 0.98f, 0.93f, 1.f));

	// darken the left side where the menu sits, and a soft vignette
	PanelStyle side;
	side.radius = 0.f;
	side.fillTop = Color(0.03f, 0.04f, 0.07f, 0.78f);
	side.fillBottom = Color(0.03f, 0.04f, 0.07f, 0.6f);
	side.shadow = Color(0.03f, 0.04f, 0.07f, 0.55f);
	side.shadowSize = 120.f;
	side.shadowOffsetY = 0.f;
	r->DrawPanel(-200.f, -50.f, 760.f, H + 100.f, side);
	PanelStyle vig;
	vig.radius = 260.f;
	vig.fillTop = vig.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	vig.shadow = Color(0.02f, 0.02f, 0.05f, 0.6f);
	vig.shadowSize = 220.f;
	vig.shadowOffsetY = 0.f;
	vig.inverseShadow = true;
	r->DrawPanel(W * 0.1f, H * 0.12f, W * 0.8f, H * 0.76f, vig);

	const float x = 96.f;
	const float intro = EaseOut(m_T / 1.2f);
	const float ty = H * 0.16f - (1.f - intro) * 20.f;
	TextOutlined(m_Ctx.huge, L"햇살마을", x, ty, Fade(Color(1.f, 0.95f, 0.82f), intro), Fade(Color(0.2f, 0.1f, 0.05f), 0.55f * intro), 3.f);
	r->DrawRect(x + 4.f, ty + 112.f, 64.f, 3.f, Fade(GOLD, intro));
	m_Ctx.text.Draw(L"기억이 쌓이는 마을의 쿼터뷰 라이프 RPG", x + 4.f, ty + 126.f, Fade(Color(0.92f, 0.88f, 0.8f), intro));

	const float y0 = MenuTop(H, (int)m_Menu.size());
	for (int i = 0; i < (int)m_Menu.size(); ++i)
	{
		const float appear = EaseOut((m_T - 0.3f - i * 0.08f) / 0.4f);
		if (appear <= 0.f)
			continue;
		const bool sel = i == m_Selected;
		const float bx = x - (1.f - appear) * 30.f + (sel ? EaseOut(m_SelectT / 0.18f) * 12.f : 0.f);
		Button(m_Ctx, m_Menu[i].label, bx, y0 + i * (BTN_H + BTN_GAP), BTN_W, BTN_H, sel, appear);
		if (sel)
			m_Ctx.textBold.Draw(L"▶", bx - 32.f, TextTop(m_Ctx.textBold, y0 + i * (BTN_H + BTN_GAP), BTN_H), Fade(GOLD, appear));
	}
	const float descA = EaseOut(m_SelectT / 0.25f) * EaseOut((m_T - 0.6f) / 0.4f);
	m_Ctx.small.Draw(m_Menu[m_Selected].desc, x, y0 + (int)m_Menu.size() * (BTN_H + BTN_GAP) + 10.f, Fade(Color(0.85f, 0.83f, 0.78f), descA));

	const float kx = x;
	const float ky = H - 58.f;
	float cx = kx;
	cx += Keycap(m_Ctx, L"W", cx, ky, 0.9f) + 4.f;
	cx += Keycap(m_Ctx, L"S", cx, ky, 0.9f) + 8.f;
	m_Ctx.small.Draw(L"선택", cx, TextTop(m_Ctx.small, ky, 26.f), Fade(INK, 0.9f));
	cx += m_Ctx.small.Measure(L"선택") + 22.f;
	cx += Keycap(m_Ctx, L"SPACE", cx, ky, 0.9f) + 8.f;
	m_Ctx.small.Draw(L"결정", cx, TextTop(m_Ctx.small, ky, 26.f), Fade(INK, 0.9f));
	const std::wstring credit = L"2026-2 게임소프트웨어공학";
	m_Ctx.small.Draw(credit, W - 40.f - m_Ctx.small.Measure(credit), H - 54.f, Color(0.8f, 0.8f, 0.78f, 0.7f));
	r->Flush();
}
