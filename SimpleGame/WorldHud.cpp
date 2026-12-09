#include "stdafx.h"
#include "WorldScene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// HUD, world-space labels and the modal windows of the hunting field.

using namespace Ui;

namespace
{
	const Color C_HP_TOP = Color::Rgb(246, 98, 96);
	const Color C_HP_BOTTOM = Color::Rgb(186, 44, 62);
	const Color C_EXP_TOP = Color::Rgb(255, 222, 120);
	const Color C_EXP_BOTTOM = Color::Rgb(222, 150, 50);
	const Color C_GOOD = Color::Rgb(130, 230, 130);

	struct AttrInfo
	{
		const wchar_t* name;
		const wchar_t* letter;
		const wchar_t* desc;
		Color color;
	};

	const AttrInfo ATTRS[ATTR_COUNT] = {
		{ L"힘", L"힘", L"공격력이 크게 오릅니다", Color::Rgb(220, 92, 84) },
		{ L"민첩", L"민", L"공격·이동 속도와 치명타 확률이 오릅니다", Color::Rgb(86, 176, 110) },
		{ L"체력", L"체", L"최대 체력과 방어력이 오릅니다", Color::Rgb(90, 140, 220) },
		{ L"행운", L"운", L"치명타 피해와 아이템 드롭률이 오릅니다", Color::Rgb(206, 150, 60) },
	};

	const int PAUSE_ROWS = 3;      // continue, back to the hub, title
	const int RESULT_BUTTONS = 3;  // keep exploring, back to the hub, title

	// the result window's buttons share one row along its bottom edge
	void ResultButtonRect(float px, float py, float pw, float ph, int i, float& x, float& y, float& w, float& h)
	{
		w = 232.f;
		h = 52.f;
		x = px + pw * 0.5f - (w * RESULT_BUTTONS + 14.f * (RESULT_BUTTONS - 1)) * 0.5f + i * (w + 14.f);
		y = py + ph - 80.f;
	}

	void MenuRect(const Renderer* r, int i, float top, float& x, float& y, float& w, float& h)
	{
		w = 320.f;
		h = 52.f;
		x = std::floor(r->Width() * 0.5f - w * 0.5f);
		y = top + i * 64.f;
	}

	std::wstring Fmt(const wchar_t* fmt, double v)
	{
		wchar_t buf[64];
		swprintf_s(buf, fmt, v);
		return buf;
	}

	int CumulativeExp(int level, int exp)
	{
		int total = exp;
		for (int l = 1; l < level; ++l)
			total += ExpToNext(l);
		return total;
	}

	void Dim(Renderer* r, float a)
	{
		r->DrawRect(0.f, 0.f, (float)r->Width(), (float)r->Height(), Color(0.02f, 0.02f, 0.05f, a));
	}

	PanelStyle WindowPanel()
	{
		PanelStyle s = DarkPanel();
		s.radius = 20.f;
		s.fillTop = Color(0.12f, 0.12f, 0.19f, 0.97f);
		s.fillBottom = Color(0.07f, 0.07f, 0.12f, 0.98f);
		s.border = Color(0.95f, 0.82f, 0.54f, 0.85f);
		s.borderWidth = 2.f;
		s.shadowSize = 22.f;
		s.shadow = Color(0.f, 0.f, 0.f, 0.55f);
		return s;
	}
}

// ---------------------------------------------------------------------------
// windows: input
// ---------------------------------------------------------------------------
WorldScene::StatLayout WorldScene::ComputeStatLayout() const
{
	StatLayout L;
	L.w = 940.f;
	L.h = 560.f;
	L.x = std::floor((m_R->Width() - L.w) * 0.5f);
	L.y = std::floor((m_R->Height() - L.h) * 0.5f + (1.f - EaseOut(m_OverlayT / 0.25f)) * 20.f);
	for (int a = 0; a < ATTR_COUNT; ++a)
		L.rowY[a] = L.y + 150.f + a * 80.f;
	L.btnSize = 36.f;
	L.plusX = L.x + 34.f + 426.f - L.btnSize - 14.f;
	L.minusX = L.plusX - L.btnSize - 10.f;
	L.btnY = 18.f;
	L.actionW = 150.f;
	L.actionH = 46.f;
	L.actionY = L.y + 478.f;
	L.resetX = L.x + 34.f + 60.f;
	L.applyX = L.resetX + L.actionW + 16.f;
	L.closeSize = 36.f;
	L.closeX = L.x + L.w - 54.f;
	L.closeY = L.y + 20.f;
	return L;
}

void WorldScene::ApplyStats()
{
	int spent = 0;
	for (int a = 0; a < ATTR_COUNT; ++a)
		spent += m_Pending[a];
	if (spent <= 0)
		return;
	const int oldMax = m_P.Stats().maxHp;
	for (int a = 0; a < ATTR_COUNT; ++a)
	{
		m_P.attr[a] += m_Pending[a];
		m_Pending[a] = 0;
	}
	m_P.points -= spent;
	m_P.hp += (float)(m_P.Stats().maxHp - oldMax);
	m_StatsApplied = true;
	m_Toasts.Push(L"능력치를 적용했습니다  (포인트 " + std::to_wstring(spent) + L" 사용)", C_GOOD);
	Burst(Me().x, Me().y, 40.f, 20, C_GOOD, 3.f, 3.f);
}

void WorldScene::UpdateOverlay(float dt)
{
	(void)dt;
	Input& in = m_Ctx.input;
	const bool click = in.Pressed(Input::MouseLeft) && in.MouseInside();
	const float mx = in.MouseX(), my = in.MouseY();
	auto moveRow = [&](int count) {
		if (in.Pressed(Input::Up))
		{
			m_MenuRow = (m_MenuRow + count - 1) % count;
			m_RowAnim = 0.f;
		}
		if (in.Pressed(Input::Down))
		{
			m_MenuRow = (m_MenuRow + 1) % count;
			m_RowAnim = 0.f;
		}
	};

	if (m_Overlay == Overlay::Worlds)
	{
		if (in.Pressed(Input::Cancel))
		{
			m_Overlay = Overlay::None;
			return;
		}
		const int n = (int)m_Worlds.size();
		moveRow(n + 1);   // the last row closes the list
		if (in.Pressed(Input::Confirm))
		{
			if (m_MenuRow >= n || m_Worlds[m_MenuRow].here)
				m_Overlay = Overlay::None;
			else if (!m_Worlds[m_MenuRow].available)
				m_Toasts.Push(m_Worlds[m_MenuRow].name + L" - 아직 연결되지 않은 월드입니다", Color::Rgb(255, 190, 120));
			else
			{
				m_LaunchWorld = m_MenuRow;   // saved, then started when the game closes (BeforeQuit)
				m_Request = SceneId::Quit;
				m_Overlay = Overlay::None;
			}
		}
		m_RowAnim += dt;
		return;
	}

	if (m_Overlay == Overlay::Quests)
	{
		if (in.Pressed(Input::Quests) || in.Pressed(Input::Cancel) || click)
			m_Overlay = Overlay::None;
		return;
	}

	if (m_Overlay == Overlay::Stats)
	{
		if (in.Pressed(Input::Stats) || in.Pressed(Input::Cancel))
		{
			m_Overlay = Overlay::None;
			return;
		}
		moveRow(6);
		int spent = 0;
		for (int a = 0; a < ATTR_COUNT; ++a)
			spent += m_Pending[a];
		const int available = m_P.points - spent;
		auto inc = [&](int a) {
			if (m_P.points - spent > 0)
			{
				++m_Pending[a];
				++spent;
			}
		};
		auto dec = [&](int a) {
			if (m_Pending[a] > 0)
			{
				--m_Pending[a];
				--spent;
			}
		};
		(void)available;
		if (m_MenuRow < ATTR_COUNT)
		{
			if (in.Pressed(Input::Left)) dec(m_MenuRow);
			if (in.Pressed(Input::Right) || in.Pressed(Input::Confirm)) inc(m_MenuRow);
		}
		else if (in.Pressed(Input::Confirm))
		{
			if (m_MenuRow == 4)
				std::fill(std::begin(m_Pending), std::end(m_Pending), 0);
			else
				ApplyStats();
		}

		const StatLayout L = ComputeStatLayout();
		for (int a = 0; a < ATTR_COUNT; ++a)
		{
			if (in.MouseMoved() && Hit(mx, my, L.x + 24.f, L.rowY[a], 440.f, 72.f))
				m_MenuRow = a;
			if (!click)
				continue;
			if (Hit(mx, my, L.minusX, L.rowY[a] + L.btnY, L.btnSize, L.btnSize)) dec(a);
			if (Hit(mx, my, L.plusX, L.rowY[a] + L.btnY, L.btnSize, L.btnSize)) inc(a);
		}
		if (in.MouseMoved() && Hit(mx, my, L.resetX, L.actionY, L.actionW, L.actionH)) m_MenuRow = 4;
		if (in.MouseMoved() && Hit(mx, my, L.applyX, L.actionY, L.actionW, L.actionH)) m_MenuRow = 5;
		if (click)
		{
			if (Hit(mx, my, L.resetX, L.actionY, L.actionW, L.actionH))
				std::fill(std::begin(m_Pending), std::end(m_Pending), 0);
			if (Hit(mx, my, L.applyX, L.actionY, L.actionW, L.actionH))
				ApplyStats();
			if (Hit(mx, my, L.closeX, L.closeY, L.closeSize, L.closeSize))
				m_Overlay = Overlay::None;
		}
		m_RowAnim += dt;
		return;
	}

	if (m_Overlay == Overlay::Pause)
	{
		if (in.Pressed(Input::Cancel))
		{
			m_Overlay = Overlay::None;
			return;
		}
		moveRow(PAUSE_ROWS);
		const float top = m_R->Height() * 0.5f - 60.f;
		int chosen = in.Pressed(Input::Confirm) ? m_MenuRow : -1;
		for (int i = 0; i < PAUSE_ROWS; ++i)
		{
			float x, y, w, h;
			MenuRect(m_R, i, top, x, y, w, h);
			if (in.MouseMoved() && Hit(mx, my, x, y, w, h))
				m_MenuRow = i;
			if (click && Hit(mx, my, x, y, w, h))
				chosen = i;
		}
		if (chosen == 0)
			m_Overlay = Overlay::None;
		else if (chosen == 1 && Alive(Me()))
		{
			// the walk home takes a while in this world: a quick way back to the hub
			Me().x = m_Layout.start.x;
			Me().y = m_Layout.start.y;
			WorldView::Follow(m_Cam, Me().x, Me().y, 0.f, true);
			m_Overlay = Overlay::None;
			m_Toasts.Push(m_Def.villages.empty() ? std::wstring(L"마을로 돌아왔습니다") : m_Def.villages[0].name + L"로 돌아왔습니다",
				Color::Rgb(130, 190, 255));
		}
		else if (chosen == 2)
			m_Request = SceneId::Title;
		m_RowAnim += dt;
		return;
	}

	if (m_Overlay == Overlay::Result)
	{
		if (m_OverlayT < 0.9f)
			return;
		if (in.Pressed(Input::Left) || in.Pressed(Input::Up)) m_MenuRow = std::max(0, m_MenuRow - 1);
		if (in.Pressed(Input::Right) || in.Pressed(Input::Down)) m_MenuRow = std::min(RESULT_BUTTONS - 1, m_MenuRow + 1);
		const float pw = 780.f, ph = 580.f;
		const float px = std::floor((m_R->Width() - pw) * 0.5f), py = std::floor((m_R->Height() - ph) * 0.5f);
		int chosen = in.Pressed(Input::Confirm) ? m_MenuRow : -1;
		for (int i = 0; i < RESULT_BUTTONS; ++i)
		{
			float bx, by, bw, bh;
			ResultButtonRect(px, py, pw, ph, i, bx, by, bw, bh);
			if (in.MouseMoved() && Hit(mx, my, bx, by, bw, bh))
				m_MenuRow = i;
			if (click && Hit(mx, my, bx, by, bw, bh))
				chosen = i;
		}
		if (chosen == 0)
			m_Overlay = Overlay::None;
		else if (chosen == 1)
		{
			Me().x = m_Layout.start.x;
			Me().y = m_Layout.start.y;
			WorldView::Follow(m_Cam, Me().x, Me().y, 0.f, true);
			m_Overlay = Overlay::None;
		}
		else if (chosen == 2)
			m_Request = SceneId::Title;
	}

	if (m_Overlay == Overlay::Shop)
	{
		if (in.Pressed(Input::Cancel))
		{
			CloseShop();
			return;
		}
		if (in.Pressed(Input::Left) || in.Pressed(Input::Right) || in.Pressed(Input::Stats))
		{
			m_ShopSellMode = !m_ShopSellMode;
			m_MenuRow = 0;
			m_RowAnim = 0.f;
		}
		const std::vector<ShopRow> rows = BuildShopRows();
		const int n = (int)rows.size();
		if (n > 0)
		{
			m_MenuRow = std::max(0, std::min(n - 1, m_MenuRow));
			moveRow(n);
		}
		else
			m_MenuRow = 0;

		const float pw = 760.f, ph = 560.f;
		const float px = std::floor((m_R->Width() - pw) * 0.5f);
		const float py = std::floor((m_R->Height() - ph) * 0.5f + (1.f - EaseOut(m_OverlayT / 0.25f)) * 20.f);
		const float closeX = px + pw - 54.f, closeY = py + 20.f, closeSize = 36.f;
		const float tabY = py + 88.f, tabW = 156.f, tabH = 38.f;
		if (click)
		{
			if (Hit(mx, my, closeX, closeY, closeSize, closeSize))
			{
				CloseShop();
				return;
			}
			if (Hit(mx, my, px + 34.f, tabY, tabW, tabH))
			{
				m_ShopSellMode = false;
				m_MenuRow = 0;
				return;
			}
			if (Hit(mx, my, px + 202.f, tabY, tabW, tabH))
			{
				m_ShopSellMode = true;
				m_MenuRow = 0;
				return;
			}
		}
		int chosen = (in.Pressed(Input::Confirm) && n > 0) ? m_MenuRow : -1;
		for (int i = 0; i < n && i < 6; ++i)
		{
			const float ry = py + 140.f + i * 64.f;
			if (in.MouseMoved() && Hit(mx, my, px + 34.f, ry, pw - 68.f, 58.f))
				m_MenuRow = i;
			if (click && Hit(mx, my, px + 34.f, ry, pw - 68.f, 58.f))
				chosen = i;
		}
		if (chosen >= 0 && chosen < n)
			ExecuteShopAction(chosen);
		m_RowAnim += dt;
		return;
	}
}

// ---------------------------------------------------------------------------
// world-space UI
// ---------------------------------------------------------------------------
void WorldScene::DrawWorldUi()
{
	Font& tiny = m_Ctx.tiny;
	for (const Monster& m : m_Monsters)
	{
		if (m.state == MState::Dead || m.state == MState::Dying)
			continue;
		const MonsterDef& def = *m.def;
		float sx, sy;
		ToScreen(m.x, m.y, sx, sy);
		if (sx < -100.f || sy < -100.f || sx > m_R->Width() + 100.f || sy > m_R->Height() + 200.f)
			continue;
		const float top = sy - def.hpBarHeight * def.scale - m.z;
		const float dx = m.x - Me().x, dy = m.y - Me().y;
		const bool nearElite = def.elite && std::fabs(dx) < 12.f && std::fabs(dy) < 12.f && (dx * dx + dy * dy < 144.f);
		const bool show = m.hpShow > 0.f || m.hp < def.hp || nearElite;
		if (show && m.spawnFx <= 0.f)
		{
			const float a = def.elite ? 1.f : Clamp01(m.hpShow / 0.5f + (m.hp < def.hp ? 0.6f : 0.f));
			const float w = def.elite ? 120.f : 54.f, h = def.elite ? 12.f : 8.f;
			Bar(m_R, std::floor(sx - w * 0.5f), std::floor(top - 14.f), w, h, m.hp / def.hp,
				def.elite ? Color::Rgb(250, 120, 200) : C_HP_TOP, def.elite ? Color::Rgb(170, 60, 150) : C_HP_BOTTOM, a, m.hpTrail);
			if (def.elite || m.hpShow > 0.f)
			{
				const std::wstring label = L"Lv." + std::to_wstring(def.level) + L" " + def.name;
				const float tw = tiny.Measure(label);
				TextOutlined(tiny, label, std::floor(sx - tw * 0.5f), std::floor(top - 36.f),
					Fade(def.elite ? C_EXP_TOP : INK, a), Fade(Color(0.08f, 0.06f, 0.1f), 0.85f * a), 1.5f);
			}
		}
		if (m.alertT >= 0.f && m.alertT < 0.8f)
		{
			const float pop = EaseOutBack(m.alertT / 0.25f);
			const float a = Clamp01((0.8f - m.alertT) / 0.25f);
			TextOutlined(m_Ctx.title, L"!", std::floor(sx - 8.f), std::floor(top - 100.f - pop * 8.f),
				Fade(Color::Rgb(255, 214, 80), a), Fade(Color::Rgb(120, 30, 20), a), 2.5f);
		}
	}
	DrawActorTags();
	DrawNpcBubbles();

	for (const FloatText& t : m_Texts)
	{
		float sx, sy;
		ToScreen(t.x, t.y, sx, sy);
		const float k = t.t / t.life;
		const float a = 1.f - Clamp01((k - 0.65f) / 0.35f);
		const float rise = EaseOut(k) * (t.style == 2 ? 36.f : 48.f);
		Font& f = t.style == 1 ? m_Ctx.title : (t.style == 2 ? m_Ctx.smallBold : m_Ctx.number);
		const float tw = f.Measure(t.text);
		float y = sy - t.z - rise;
		if (t.style == 1)
			y -= (1.f - EaseOutBack(t.t / 0.18f)) * 16.f;
		TextOutlined(f, t.text, std::floor(sx - tw * 0.5f), std::floor(y), Fade(t.color, a),
			Fade(Color(0.12f, 0.04f, 0.06f), 0.9f * a), t.style == 1 ? 3.f : 2.f);
	}

	float psx, psy;
	ToScreen(Me().x, Me().y, psx, psy);
	if (m_ExpPopupValue > 0)
	{
		const std::wstring s = L"+" + std::to_wstring(m_ExpPopupValue) + L" EXP";
		const float a = Clamp01(m_ExpPopup / 0.4f);
		const float tw = m_Ctx.smallBold.Measure(s);
		TextOutlined(m_Ctx.smallBold, s, std::floor(psx - tw * 0.5f), std::floor(psy - 132.f - (1.3f - m_ExpPopup) * 10.f),
			Fade(Color::Rgb(186, 250, 130), a), Fade(Color(0.05f, 0.15f, 0.05f), 0.9f * a), 2.f);
	}

	auto prompt = [&](float wx, float wy, const std::wstring& label) {
		float sx, sy;
		ToScreen(wx, wy, sx, sy);
		const float kw = m_Ctx.smallBold.Measure(L"SPACE") + 18.f;
		const float w = kw + m_Ctx.small.Measure(label) + 30.f;
		PanelStyle pill = DarkPanel();
		pill.radius = 17.f;
		const float x = std::floor(sx - w * 0.5f), y = std::floor(sy - 96.f);
		m_R->DrawPanel(x, y, w, 34.f, pill);
		Keycap(m_Ctx, L"SPACE", x + 6.f, y + 4.f, 1.f);
		m_Ctx.small.Draw(label, x + kw + 16.f, TextTop(m_Ctx.small, y, 34.f), INK);
	};
	if (m_Overlay == Overlay::None && Me().deadT < 0.f && !m_Dialogue.Active())
	{
		const int c = NearestChest();
		const int npc = c < 0 ? NearestTalkable() : -1;
		if (c >= 0)
			prompt(m_Chests[c].x, m_Chests[c].y, L"보물상자 열기");
		else if (PreferBusStop(npc))
			prompt(m_Layout.busStop.x, m_Layout.busStop.y, L"정류장 - 다른 월드로");
		else if (npc >= 0)
			prompt(m_Actors[npc].x, m_Actors[npc].y, L"대화하기");
	}
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------
void WorldScene::DrawHud()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();

	PanelStyle warm;
	warm.radius = 0.f;
	warm.fillTop = Color(1.f, 0.80f, 0.52f, 0.12f);
	warm.fillBottom = Color(1.f, 0.85f, 0.65f, 0.f);
	warm.shadow.a = 0.f;
	r->DrawPanel(0.f, 0.f, W, H * 0.6f, warm);
	PanelStyle vig;
	vig.radius = 260.f;
	vig.fillTop = vig.fillBottom = Color(0.f, 0.f, 0.f, 0.f);
	vig.shadow = Color(0.06f, 0.03f, 0.08f, 0.5f);
	vig.shadowSize = 230.f;
	vig.shadowOffsetY = 0.f;
	vig.inverseShadow = true;
	r->DrawPanel(W * 0.12f, H * 0.14f, W * 0.76f, H * 0.72f, vig);

	const DerivedStats st = m_P.Stats();
	const float hpFrac = m_P.hp / std::max(1, st.maxHp);
	const float danger = std::max(m_HurtVignette, hpFrac < 0.3f && Me().deadT < 0.f ? (0.45f + 0.25f * std::sin(m_Ctx.time * 6.f)) : 0.f);
	if (danger > 0.f)
	{
		PanelStyle red = vig;
		red.shadow = Color(0.75f, 0.05f, 0.08f, 0.6f * danger);
		red.shadowSize = 160.f;
		r->DrawPanel(W * 0.08f, H * 0.1f, W * 0.84f, H * 0.8f, red);
	}

	if (m_Overlay == Overlay::Result)
	{
		DrawResult();
		return;
	}

	DrawPlayerPanel();
	float y = 128.f;
	DrawPkStatus(y);
	y += 42.f;
	if (m_CurrentVillage >= 0)
	{
		DrawVillagePanel(y);
		y += 70.f;
	}
	if (m_P.points > 0)
	{
		const float pulse = 0.6f + 0.4f * std::sin(m_Ctx.time * 5.f);
		const std::wstring label = L"스탯 포인트 " + std::to_wstring(m_P.points) + L"  분배하기";
		const float w = m_Ctx.smallBold.Measure(label) + 76.f;
		PanelStyle pill;
		pill.radius = 17.f;
		pill.fillTop = Color::Rgb(255, 224, 140, 0.95f);
		pill.fillBottom = Color::Rgb(232, 170, 70, 0.95f);
		pill.border = Color(1.f, 0.97f, 0.85f, pulse);
		pill.borderWidth = 2.f;
		pill.shadow = Color(1.f, 0.7f, 0.2f, 0.35f * pulse);
		pill.shadowSize = 10.f;
		pill.shadowOffsetY = 0.f;
		r->DrawPanel(20.f, y, w, 34.f, pill);
		m_Ctx.smallBold.Draw(label, 36.f, TextTop(m_Ctx.smallBold, y, 34.f), Color::Rgb(70, 40, 16));
		Keycap(m_Ctx, L"C", 20.f + w - 40.f, y + 4.f, 1.f);
		y += 46.f;
	}
	DrawObjectives(y);
	DrawMinimap();
	m_Toasts.Draw(m_Ctx, W - 34.f, 196.f);
	DrawQuickBar();
	DrawBanner();

	if (m_Overlay == Overlay::None && !m_Dialogue.Active())
	{
		const std::wstring hint = L"WASD 이동   J·클릭 공격   Q 물약   P PK 모드   SPACE 대화·상호작용   C 캐릭터   L 부탁   ESC 메뉴";
		const float hw = m_Ctx.tiny.Measure(hint) + 28.f;
		PanelStyle pill = DarkPanel();
		pill.radius = 13.f;
		pill.shadowSize = 4.f;
		r->DrawPanel(W - hw - 24.f, H - 50.f, hw, 26.f, pill, 0.85f);
		m_Ctx.tiny.Draw(hint, W - hw - 10.f, TextTop(m_Ctx.tiny, H - 50.f, 26.f), Fade(INK, 0.9f));
	}

	DrawDeath();
	if (m_Dialogue.Active() && m_Overlay == Overlay::None)
		m_Dialogue.Draw();
	if (m_Overlay == Overlay::Stats)
		DrawStatWindow();
	else if (m_Overlay == Overlay::Pause)
		DrawPauseMenu();
	else if (m_Overlay == Overlay::Shop)
		DrawShopWindow();
	else if (m_Overlay == Overlay::Quests)
		DrawQuestLog();
	else if (m_Overlay == Overlay::Worlds)
		DrawWorldGate();
}

void WorldScene::DrawPlayerPanel()
{
	Renderer* r = m_R;
	const DerivedStats st = m_P.Stats();
	const float x = 20.f, y = 18.f, w = 380.f, h = 100.f;
	r->DrawPanel(x, y, w, h, DarkPanel());

	PanelStyle frame;
	frame.radius = 36.f;
	frame.fillTop = Color::Rgb(120, 160, 220);
	frame.fillBottom = Color::Rgb(56, 84, 140);
	frame.border = Color(1.f, 0.9f, 0.7f, 0.9f);
	frame.borderWidth = 2.f;
	frame.shadowSize = 4.f;
	r->DrawPanel(x + 12.f, y + 12.f, 72.f, 72.f, frame);
	if (const Sprite* s = m_PlayerSprites->idle[0][0])
	{
		const float crop = 0.5f, sc = std::min(1.1f, 64.f / s->w);
		r->DrawSprite(*s->tex, std::floor(x + 48.f - s->w * sc * 0.5f), y + 16.f, s->w * sc, s->h * crop * sc,
			s->u0, s->v0, s->u1, s->v0 + (s->v1 - s->v0) * crop, Color(1.f, 1.f, 1.f, 1.f));
	}
	PanelStyle badge;
	badge.radius = 11.f;
	badge.fillTop = Color::Rgb(255, 228, 150);
	badge.fillBottom = Color::Rgb(226, 162, 62);
	badge.border = Color::Rgb(120, 70, 20);
	badge.borderWidth = 1.5f;
	badge.shadowSize = 3.f;
	const std::wstring lv = L"Lv." + std::to_wstring(m_P.level);
	const float bw = m_Ctx.smallBold.Measure(lv) + 18.f;
	r->DrawPanel(std::floor(x + 48.f - bw * 0.5f), y + 72.f, bw, 24.f, badge);
	m_Ctx.smallBold.Draw(lv, std::floor(x + 48.f - bw * 0.5f) + 9.f, TextTop(m_Ctx.smallBold, y + 72.f, 24.f), Color::Rgb(70, 40, 16));

	m_Ctx.textBold.Draw(Me().name, x + 100.f, y + 8.f, Flagged(Me()) ? NameColor(Me()) : INK);
	const std::wstring atk = L"공격력 " + std::to_wstring(st.attack);
	m_Ctx.small.Draw(atk, x + w - 16.f - m_Ctx.small.Measure(atk), y + 12.f, Color(0.8f, 0.8f, 0.82f));

	const float bx = x + 100.f, bwid = w - 116.f;
	Bar(r, bx, y + 44.f, bwid, 22.f, m_P.hp / std::max(1, st.maxHp), C_HP_TOP, C_HP_BOTTOM, 1.f, Me().hpTrail);
	const std::wstring hp = std::to_wstring((int)std::ceil(m_P.hp)) + L" / " + std::to_wstring(st.maxHp);
	TextOutlined(m_Ctx.tiny, hp, std::floor(bx + bwid * 0.5f - m_Ctx.tiny.Measure(hp) * 0.5f), TextTop(m_Ctx.tiny, y + 44.f, 22.f),
		INK, Color(0.2f, 0.05f, 0.08f, 0.9f), 1.5f);
	const float need = (float)ExpToNext(m_P.level);
	Bar(r, bx, y + 72.f, bwid, 16.f, m_P.exp / need, C_EXP_TOP, C_EXP_BOTTOM);
	const std::wstring ex = L"EXP " + std::to_wstring(m_P.exp) + L" / " + std::to_wstring((int)need);
	TextOutlined(m_Ctx.tiny, ex, std::floor(bx + bwid * 0.5f - m_Ctx.tiny.Measure(ex) * 0.5f), TextTop(m_Ctx.tiny, y + 72.f, 16.f),
		INK, Color(0.25f, 0.14f, 0.02f, 0.9f), 1.5f);
}

void WorldScene::DrawObjectives(float top)
{
	struct Line { std::wstring text; std::wstring sub; bool done; bool bonus; };
	std::vector<Line> lines;
	const bool goalLevel = m_P.level >= m_GoalLevel;
	int visited = 0;
	for (unsigned char b : m_Visited)
		visited += b;
	lines.push_back({ L"다섯 마을 둘러보기  (" + std::to_wstring(visited) + L"/" + std::to_wstring(m_Visited.size()) + L")",
		visited < (int)m_Visited.size() ? L"마을 사이 길은 걸어서 20초쯤 걸립니다" : L"", visited >= (int)m_Visited.size(), false });
	lines.push_back({ L"몬스터를 사냥해 Lv." + std::to_wstring(m_GoalLevel) + L" 달성",
		L"현재 Lv." + std::to_wstring(m_P.level), goalLevel, false });
	lines.push_back({ L"스탯 포인트 분배하기  (C)",
		m_P.points > 0 ? L"남은 포인트 " + std::to_wstring(m_P.points) : (goalLevel ? L"" : L"레벨이 오르면 포인트를 얻습니다"),
		m_Cleared || (goalLevel && m_P.points == 0 && m_StatsApplied), false });
	lines.push_back({ L"보물상자 찾기  (" + std::to_wstring(m_ChestsOpened) + L"/" + std::to_wstring(m_Chests.size()) + L")",
		L"", m_ChestsOpened >= (int)m_Chests.size(), true });
	// favours in hand (quests.txt), the ones ready to hand in first
	int shown = 0;
	for (int pass = 0; pass < 2 && shown < 3; ++pass)
		for (size_t q = 0; q < m_Quests.size() && shown < 3; ++q)
		{
			const int st = m_Quests[q].state;
			if ((pass == 0 && st != QUEST_READY) || (pass == 1 && st != QUEST_ACTIVE))
				continue;
			lines.push_back({ L"부탁 · " + m_Def.quests[q].title, QuestProgressText((int)q), false, false });
			++shown;
		}

	const float x = 20.f, w = 380.f;
	float h = 58.f;
	for (const Line& l : lines)
		h += l.sub.empty() ? 30.f : 50.f;
	h += 16.f;
	m_R->DrawPanel(x, top, w, h, DarkPanel());

	PanelStyle chip;
	chip.radius = 9.f;
	chip.fillTop = Color::Rgb(250, 214, 132);
	chip.fillBottom = Color::Rgb(226, 170, 84);
	chip.shadow.a = 0.f;
	const std::wstring tag = L"할 일";
	const float cw = m_Ctx.smallBold.Measure(tag) + 18.f;
	m_R->DrawPanel(x + 16.f, top + 15.f, cw, 24.f, chip);
	m_Ctx.smallBold.Draw(tag, x + 25.f, TextTop(m_Ctx.smallBold, top + 15.f, 24.f), Color::Rgb(70, 44, 22));
	m_Ctx.smallBold.Draw(ClockText(), x + 26.f + cw, TextTop(m_Ctx.smallBold, top + 15.f, 24.f), INK);

	float ly = top + 52.f;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const Line& l = lines[i];
		PanelStyle cb;
		cb.radius = 4.f;
		cb.fillTop = cb.fillBottom = l.done ? Color::Rgb(240, 196, 108) : Color(1.f, 1.f, 1.f, 0.04f);
		cb.border = l.done ? Color::Rgb(255, 232, 170) : Color(1.f, 1.f, 1.f, l.bonus ? 0.3f : 0.55f);
		cb.borderWidth = 1.5f;
		cb.shadow.a = 0.f;
		m_R->DrawPanel(x + 20.f, ly + 4.f, 16.f, 16.f, cb);
		const Color tc = l.done ? Color(0.68f, 0.70f, 0.74f) : (l.bonus ? Color(0.8f, 0.8f, 0.82f) : INK);
		m_Ctx.small.Draw(l.text, x + 46.f, TextTop(m_Ctx.small, ly, 24.f), tc);
		if (!l.sub.empty())
		{
			if (i == 0 && !goalLevel)
			{
				const float goal = (float)CumulativeExp(m_GoalLevel, 0);
				Bar(m_R, x + 46.f, ly + 30.f, 170.f, 10.f, CumulativeExp(m_P.level, m_P.exp) / goal, C_EXP_TOP, C_EXP_BOTTOM);
				m_Ctx.tiny.Draw(l.sub, x + 228.f, ly + 24.f, Color(0.8f, 0.8f, 0.82f));
			}
			else
				m_Ctx.tiny.Draw(l.sub, x + 46.f, ly + 25.f, m_P.points > 0 && i == 1 ? C_EXP_TOP : Color(0.75f, 0.75f, 0.78f));
			ly += 50.f;
		}
		else
			ly += 30.f;
	}
}

void WorldScene::DrawMinimap()
{
	Renderer* r = m_R;
	const float W = (float)r->Width();
	const float mw = 250.f, mh = 125.f;
	const float mx = W - mw - 34.f, my = 30.f;
	r->DrawPanel(mx - 14.f, my - 12.f, mw + 28.f, mh + 48.f, DarkPanel());
	const float xy[8] = { mx + mw * 0.5f, my, mx + mw, my + mh * 0.5f, mx + mw * 0.5f, my + mh, mx, my + mh * 0.5f };
	const float uv[8] = { 0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f };
	r->DrawQuad(m_World.MinimapTexture(), xy, uv, Color(1.f, 1.f, 1.f, 0.96f));

	const float S = (float)m_World.Size();
	auto dot = [&](float wx, float wy, float size, const Color& c) {
		const float px = mx + mw * 0.5f + (wx - wy) / S * mw * 0.5f;
		const float py = my + (wx + wy) / S * mh * 0.5f;
		r->DrawSprite(m_Ctx.dot, px - size - 1.2f, py - size - 1.2f, (size + 1.2f) * 2.f, (size + 1.2f) * 2.f, 0, 0, 1, 1, Color(0.1f, 0.08f, 0.12f, 0.85f));
		r->DrawSprite(m_Ctx.dot, px - size, py - size, size * 2.f, size * 2.f, 0, 0, 1, 1, c);
	};
	for (size_t v = 0; v < m_Layout.villages.size(); ++v)
	{
		const Vec2 c = m_Layout.villages[v].center;
		const bool here = (int)v == m_CurrentVillage;
		dot(c.x, c.y, here ? 5.f : 4.f, m_Visited[v] ? Color::Rgb(255, 226, 150) : Color::Rgb(190, 190, 200));
	}
	for (const Chest& c : m_Chests)
		dot(c.x, c.y, c.opened ? 2.2f : 3.4f, c.opened ? Color(0.6f, 0.6f, 0.6f) : GOLD);
	for (const Monster& m : m_Monsters)
	{
		if (m.state == MState::Dead || m.state == MState::Dying)
			continue;
		if (m.def->elite)
			dot(m.x, m.y, 4.f + std::sin(m_Ctx.time * 4.f), Color::Rgb(240, 110, 220));
		else
		{
			const float dx = m.x - Me().x, dy = m.y - Me().y;
			if (std::fabs(dx) < 20.f && std::fabs(dy) < 20.f && (dx * dx + dy * dy < 400.f))
				dot(m.x, m.y, 1.8f, Color::Rgb(240, 90, 80));
		}
	}
	for (const Actor& a : m_Actors)
		if (a.kind == ActorKind::Bot && Alive(a))
			dot(a.x, a.y, 3.f, Flagged(a) ? NameColor(a) : Color::Rgb(150, 230, 170));
	dot(Me().x, Me().y, 4.f, Color(1.f, 1.f, 1.f, 1.f));
	const std::wstring label = (m_CurrentVillage >= 0 ? m_Def.villages[m_CurrentVillage].name : PlaceName(Me().x, Me().y)) +
		L"  ·  " + ClockText().substr(ClockText().find(L' ') + 1);
	m_Ctx.smallBold.Draw(label, mx + mw * 0.5f - m_Ctx.smallBold.Measure(label) * 0.5f, my + mh + 6.f, Fade(GOLD, 0.95f));
}

void WorldScene::DrawQuickBar()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float size = 62.f, gap = 14.f;
	const float x0 = std::floor(W * 0.5f - (size * 3 + gap * 2) * 0.5f), y = H - 96.f;

	struct Slot { const Sprite* icon; const wchar_t* key; std::wstring count; float cooldown; bool active; int badge; };
	const Slot slots[3] = {
		{ m_Ctx.atlas.Find("icon_sword"), L"J", L"", Me().attackT >= 0.f ? 1.f - Me().attackT / Me().attackDur : 0.f, Me().attackT >= 0.f, 0 },
		{ m_Ctx.atlas.Find("item_potion"), L"Q", std::to_wstring(m_P.Count("potion")), Me().potionCd, false, 0 },
		{ m_Ctx.atlas.Find("heart"), L"C", L"", 0.f, false, m_P.points },
	};
	for (int i = 0; i < 3; ++i)
	{
		const Slot& s = slots[i];
		const float x = x0 + i * (size + gap);
		PanelStyle st = DarkPanel();
		st.radius = 14.f;
		if (s.active)
			st.border = Color(1.f, 0.9f, 0.6f, 0.95f);
		r->DrawPanel(x, y, size, size, st);
		if (s.icon)
		{
			const float sc = std::min(1.f, 44.f / std::max(s.icon->w, s.icon->h));
			m_Ctx.atlas.Draw(r, s.icon, x + size * 0.5f, y + size * 0.5f + (s.icon->ay - s.icon->h * 0.5f) * sc,
				Color(1.f, 1.f, 1.f, i == 1 && m_P.Count("potion") == 0 ? 0.35f : 1.f), false, sc);
		}
		if (s.cooldown > 0.f)
		{
			const float c = Clamp01(s.cooldown);
			r->DrawRect(x + 3.f, y + 3.f + (size - 6.f) * (1.f - c), size - 6.f, (size - 6.f) * c, Color(0.f, 0.f, 0.05f, 0.5f));
		}
		if (!s.count.empty())
			TextOutlined(m_Ctx.smallBold, s.count, x + size - 8.f - m_Ctx.smallBold.Measure(s.count), y + size - 26.f, INK, Color(0, 0, 0, 0.9f), 1.5f);
		Keycap(m_Ctx, s.key, x - 6.f, y - 10.f, 1.f);
		if (s.badge > 0)
		{
			PanelStyle b;
			b.radius = 10.f;
			b.fillTop = b.fillBottom = Color::Rgb(230, 70, 70);
			b.border = Color(1.f, 1.f, 1.f, 0.9f);
			b.borderWidth = 1.5f;
			b.shadowSize = 2.f;
			r->DrawPanel(x + size - 14.f, y - 8.f, 22.f, 20.f, b);
			const std::wstring n = std::to_wstring(s.badge);
			m_Ctx.tiny.Draw(n, x + size - 3.f - m_Ctx.tiny.Measure(n) * 0.5f, TextTop(m_Ctx.tiny, y - 8.f, 20.f), INK);
		}
	}

	// thin full-width experience strip
	const float need = (float)ExpToNext(m_P.level);
	r->DrawRect(0.f, H - 7.f, W, 7.f, Color(0.02f, 0.02f, 0.05f, 0.75f));
	PanelStyle fill;
	fill.radius = 0.f;
	fill.fillTop = C_EXP_TOP;
	fill.fillBottom = C_EXP_BOTTOM;
	fill.shadow.a = 0.f;
	r->DrawPanel(0.f, H - 6.f, W * Clamp01(m_P.exp / need), 5.f, fill);
}

void WorldScene::DrawBanner()
{
	Renderer* r = m_R;
	const float W = (float)r->Width();
	if (m_BannerT >= 0.f && m_BannerT < 4.5f && m_BannerVillage >= 0)
	{
		// arriving in a village: its name, what it is like, and how it feels today
		const VillageDef& vd = m_Def.villages[m_BannerVillage];
		const float a = Clamp01(m_BannerT / 0.8f) * Clamp01((4.5f - m_BannerT) / 1.f);
		const float y = 150.f - (1.f - EaseOut(m_BannerT / 1.2f)) * 12.f;
		const std::wstring small = L"분위기 · " + m_Rumors.MoodLabel(m_BannerVillage);
		const std::wstring& big = vd.name;
		m_Ctx.smallBold.Draw(small, W * 0.5f - m_Ctx.smallBold.Measure(small) * 0.5f, y - 30.f, Fade(GOLD, a));
		TextOutlined(m_Ctx.title, big, std::floor(W * 0.5f - m_Ctx.title.Measure(big) * 0.5f), y, Fade(Color(1.f, 0.97f, 0.9f), a),
			Fade(Color(0.1f, 0.06f, 0.1f), 0.5f * a), 2.5f);
		m_Ctx.small.Draw(vd.desc, W * 0.5f - m_Ctx.small.Measure(vd.desc) * 0.5f, y + 70.f, Fade(Color(1.f, 0.94f, 0.82f), a));
	}
	if (m_LevelBannerT >= 0.f && m_LevelBannerT < 2.8f)
	{
		const float t = m_LevelBannerT;
		const float a = Clamp01(t / 0.15f) * Clamp01((2.8f - t) / 0.6f);
		const float pop = EaseOutBack(t / 0.35f);
		const std::wstring big = L"LEVEL UP!";
		const float y = 196.f - pop * 14.f;
		FxParams glow;
		glow.type = FxType::Glow;
		glow.cx = W * 0.5f;
		glow.cy = y + 44.f;
		glow.rx = 260.f;
		glow.ry = 70.f;
		glow.color = Color(1.f, 0.8f, 0.35f, 0.5f * a);
		glow.color2 = glow.color;
		r->DrawFx(glow);
		TextOutlined(m_Ctx.huge, big, std::floor(W * 0.5f - m_Ctx.huge.Measure(big) * 0.5f), y, Fade(Color::Rgb(255, 226, 120), a),
			Fade(Color::Rgb(110, 50, 10), a), 3.f);
		const std::wstring sub = L"Lv." + std::to_wstring(m_P.level) + L" 달성  ·  체력 회복  ·  스탯 포인트 +3";
		TextOutlined(m_Ctx.textBold, sub, std::floor(W * 0.5f - m_Ctx.textBold.Measure(sub) * 0.5f), y + 104.f, Fade(INK, a),
			Fade(Color(0.1f, 0.05f, 0.02f), 0.8f * a), 2.f);
	}
}

void WorldScene::DrawDeath()
{
	if (Me().deadT < 0.f)
		return;
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float a = Clamp01(Me().deadT / 0.8f) * Clamp01((2.8f - Me().deadT) / 0.4f);
	r->DrawRect(0.f, 0.f, W, H, Color(0.15f, 0.02f, 0.04f, 0.55f * a));
	const std::wstring t = L"쓰러졌습니다…";
	TextOutlined(m_Ctx.title, t, std::floor(W * 0.5f - m_Ctx.title.Measure(t) * 0.5f), H * 0.4f, Fade(INK, a), Fade(Color(0.2f, 0, 0), a), 2.f);
	const Actor& me = Me();
	if (me.killer >= 0 && me.killer < (int)m_Actors.size())
	{
		std::wstring k = m_Actors[me.killer].name + L"에게 당했습니다";
		if (me.lostGold > 0)
			k += L"  ·  " + std::to_wstring(me.lostGold) + L" G 분실";
		m_Ctx.smallBold.Draw(k, W * 0.5f - m_Ctx.smallBold.Measure(k) * 0.5f, H * 0.4f + 70.f, Fade(NameColor(m_Actors[me.killer]), a));
	}
	const std::wstring s = L"잠시 후 가까운 마을에서 깨어납니다";
	m_Ctx.small.Draw(s, W * 0.5f - m_Ctx.small.Measure(s) * 0.5f, H * 0.4f + (me.killer >= 0 ? 104.f : 70.f), Fade(Color(1.f, 0.85f, 0.85f), a));
}

// ---------------------------------------------------------------------------
// PK: name tags over other players and the status pill under the player panel
// ---------------------------------------------------------------------------
void WorldScene::DrawActorTags()
{
	Font& tiny = m_Ctx.tiny;
	const Actor& me = Me();
	const Sprite* sword = m_Ctx.atlas.Find("icon_sword");
	for (const Actor& a : m_Actors)
	{
		if (!Alive(a) || Hidden(a) || (a.local && !Flagged(a)))
			continue;
		const float dx = a.x - me.x, dy = a.y - me.y;
		if (std::fabs(dx) > 20.f || std::fabs(dy) > 20.f)
			continue;
		float sx, sy;
		ToScreen(a.x, a.y, sx, sy);
		if (sx < -100.f || sy < -100.f || sx > m_R->Width() + 100.f || sy > m_R->Height() + 200.f)
			continue;
		const float top = sy - 104.f;
		const int self = Index(a);
		const bool fighting = (a.foe == 0 && a.foeT > 0.f) || (me.foe == self && me.foeT > 0.f);
		const float maxHp = (float)std::max(1, a.prog.Stats().maxHp);

		if (IsNpc(a))
		{
			// villagers: name when you are close, health when hurt
			const Npc& n = m_Npcs[a.npc];
			const float d = std::hypot(dx, dy);
			if (d > 7.f && !fighting && a.prog.hp >= maxHp)
				continue;
			const float alpha = Clamp01((7.5f - d) / 2.f) * (n.bubbleT > 0.f ? 0.f : 1.f);
			const SpeakerInfo* sp = n.special ? FindSpeaker(n.id) : nullptr;
			// hunters wear their level; one who has outgrown the player shows it in orange
			const bool ranked = IsHunter(n) || a.prog.level > 1;
			const bool stronger = ranked && a.prog.level > m_P.level;
			const Color base = stronger ? Color::Rgb(255, 176, 92)
				: sp ? Lighten(sp->plate, 0.45f) : Lighten(RoleColor(n.role), 0.55f);
			const std::wstring label = ranked ? L"Lv." + std::to_wstring(a.prog.level) + L" " + a.name : a.name;
			if (alpha > 0.f)
			{
				const float tw = tiny.Measure(label);
				TextOutlined(tiny, label, std::floor(sx - tw * 0.5f), std::floor(top - 22.f), Fade(base, alpha),
					Fade(Color(0.08f, 0.06f, 0.1f), 0.9f * alpha), 1.5f);
				if (sword && me.pkMode && CanAttack(me, a))
				{
					const float sc = 16.f / std::max(sword->w, sword->h);
					m_Ctx.atlas.Draw(m_R, sword, std::floor(sx - tw * 0.5f - 11.f), std::floor(top - 11.f) + (sword->ay - sword->h * 0.5f) * sc,
						Color(1.f, 0.55f, 0.5f, alpha), false, sc);
				}
			}
			if (fighting || a.prog.hp < maxHp)
			{
				const float w = 48.f;
				const bool guard = IsHunter(n);
				Bar(m_R, std::floor(sx - w * 0.5f), std::floor(top), w, 6.f, a.prog.hp / maxHp,
					guard ? Color::Rgb(120, 150, 230) : Color::Rgb(240, 200, 120), guard ? Color::Rgb(60, 80, 160) : Color::Rgb(190, 130, 60),
					1.f, a.hpTrail);
			}
			continue;
		}

		const Color c = NameColor(a);
		const std::wstring label = a.local ? a.name : L"Lv." + std::to_wstring(a.prog.level) + L" " + a.name;
		const float tw = tiny.Measure(label);
		TextOutlined(tiny, label, std::floor(sx - tw * 0.5f), std::floor(top - 22.f), c, Color(0.08f, 0.06f, 0.1f, 0.9f), 1.5f);
		if (a.local)
			continue;

		// health bar while hurt or while fighting us
		if (fighting || a.prog.hp < maxHp)
		{
			const float w = 54.f;
			Bar(m_R, std::floor(sx - w * 0.5f), std::floor(top), w, 7.f, a.prog.hp / maxHp,
				Red(a) ? C_HP_TOP : Color::Rgb(120, 210, 120), Red(a) ? C_HP_BOTTOM : Color::Rgb(56, 150, 70), 1.f, a.hpTrail);
		}
		// sword mark when this player can be attacked right now
		if (sword && CanAttack(me, a))
		{
			const float sc = 18.f / std::max(sword->w, sword->h);
			m_Ctx.atlas.Draw(m_R, sword, std::floor(sx - tw * 0.5f - 12.f), std::floor(top - 11.f) + (sword->ay - sword->h * 0.5f) * sc,
				Color(1.f, 0.55f, 0.5f, 1.f), false, sc);
		}
	}
}

// Speech bubbles: chatter, screams, and gossip you can overhear when you stand close enough.
void WorldScene::DrawNpcBubbles()
{
	Font& tiny = m_Ctx.tiny;
	const Actor& me = Me();
	for (const Npc& n : m_Npcs)
	{
		if (n.bubbleT <= 0.f || n.bubble.empty() || n.indoors)
			continue;
		const Actor& a = m_Actors[n.actor];
		if (!Alive(a))
			continue;
		const float dx = a.x - me.x, dy = a.y - me.y;
		if (std::fabs(dx) > 18.f || std::fabs(dy) > 18.f)
			continue;
		float sx, sy;
		ToScreen(a.x, a.y, sx, sy);
		if (sx < -150.f || sy < -50.f || sx > m_R->Width() + 150.f || sy > m_R->Height() + 200.f)
			continue;
		const float d = std::hypot(dx, dy);
		const bool overheard = d < 6.5f;
		// rumors are whispered: from afar you only see that something is being passed on
		std::wstring text = n.bubble;
		if (n.bubbleRumor && !overheard)
			text = L"…수군수군…";
		else if (!n.bubbleRumor && d > 12.f)
			text = L"…";
		const std::vector<std::wstring> lines = tiny.Wrap(text, 250.f);
		const int count = std::min(3, (int)lines.size());
		float w = 0.f;
		for (int i = 0; i < count; ++i)
			w = std::max(w, tiny.Measure(lines[i]));
		w += 22.f;
		const float lh = tiny.LineHeight();
		const float h = lh * count + 14.f;
		const float a01 = Clamp01(n.bubbleT / 0.3f);
		const float x = std::floor(sx - w * 0.5f), y = std::floor(sy - 128.f - h);
		PanelStyle st;
		st.radius = 10.f;
		const bool hot = n.bubbleRumor && overheard;
		st.fillTop = hot ? Color(1.f, 0.97f, 0.9f, 0.96f) : Color(1.f, 1.f, 1.f, 0.92f);
		st.fillBottom = hot ? Color(0.98f, 0.92f, 0.82f, 0.96f) : Color(0.94f, 0.94f, 0.97f, 0.92f);
		st.border = n.bubbleAboutPlayer && hot ? Color::Rgb(206, 128, 255) : Color(0.3f, 0.25f, 0.3f, 0.5f);
		st.borderWidth = n.bubbleAboutPlayer && hot ? 2.f : 1.f;
		st.shadowSize = 4.f;
		st.shadowOffsetY = 2.f;
		m_R->DrawPanel(x, y, w, h, st, a01);
		// little tail toward the speaker
		m_R->DrawRect(std::floor(sx - 3.f), y + h - 1.f, 6.f, 6.f, Color(st.fillBottom.r, st.fillBottom.g, st.fillBottom.b, st.fillBottom.a * a01));
		for (int i = 0; i < count; ++i)
			tiny.Draw(lines[i], x + 11.f, y + 7.f + lh * i, Fade(Color::Rgb(52, 40, 52), a01));
	}
}

// Where you are, and how this village feels today (and about you).
void WorldScene::DrawVillagePanel(float y)
{
	const int v = m_CurrentVillage;
	const VillageMood& m = m_Rumors.Mood(v);
	const float x = 20.f, w = 380.f, h = 60.f;
	m_R->DrawPanel(x, y, w, h, DarkPanel());
	const std::wstring name = m_Def.villages[v].name;
	const std::wstring mood = m_Rumors.MoodLabel(v);
	const std::string key = m_Rumors.MoodKey(v);
	const Color moodColor = key == "fear" ? Color::Rgb(255, 100, 96) : key == "uneasy" ? Color::Rgb(255, 180, 110)
		: key == "lively" ? Color::Rgb(150, 230, 140) : Color::Rgb(170, 210, 255);
	m_Ctx.smallBold.Draw(name, x + 14.f, y + 6.f, INK);
	const float nx = x + 22.f + m_Ctx.smallBold.Measure(name);
	m_Ctx.small.Draw(L"· " + mood, nx, y + 6.f, moodColor);
	const std::wstring rep = m.trust >= 65.f ? L"평판 좋음" : m.trust >= 40.f ? L"평판 보통" : m.trust >= 22.f ? L"경계함" : L"적대적";
	m_Ctx.small.Draw(rep, x + w - 14.f - m_Ctx.small.Measure(rep), y + 6.f,
		m.trust >= 40.f ? Color(0.85f, 0.85f, 0.9f) : Color::Rgb(255, 150, 130));
	struct Meter { const wchar_t* label; float value; Color top, bottom; };
	const Meter meters[4] = {
		{ L"안전", m.safety, Color::Rgb(130, 200, 255), Color::Rgb(70, 130, 200) },
		{ L"활기", m.cheer, Color::Rgb(255, 214, 120), Color::Rgb(220, 150, 60) },
		{ L"평판", m.trust, Color::Rgb(150, 230, 150), Color::Rgb(70, 160, 90) },
		{ L"소문", std::min(100.f, m.buzz), Color::Rgb(210, 160, 255), Color::Rgb(140, 90, 200) },
	};
	const float cw = (w - 28.f) / 4.f;
	for (int i = 0; i < 4; ++i)
	{
		const float mx = x + 14.f + i * cw;
		m_Ctx.tiny.Draw(meters[i].label, mx, y + 34.f, Color(0.75f, 0.75f, 0.8f));
		Bar(m_R, mx + 30.f, y + 38.f, cw - 38.f, 8.f, Clamp01(meters[i].value / 100.f), meters[i].top, meters[i].bottom);
	}
}

void WorldScene::DrawPkStatus(float y)
{
	Renderer* r = m_R;
	const Actor& me = Me();
	const bool safe = me.inSafe;
	const std::wstring mode = me.pkMode ? L"PK ON" : L"PK OFF";
	const std::wstring zone = safe ? L"마을 · 모험가끼리 휴전" : L"PK 가능 지역";
	const std::wstring karma = L"성향 " + std::to_wstring(m_P.karma);
	Font& f = m_Ctx.smallBold;
	const float w = 28.f + f.Measure(mode) + 18.f + m_Ctx.small.Measure(zone) + 18.f + m_Ctx.small.Measure(karma) + 44.f;

	PanelStyle pill = DarkPanel();
	pill.radius = 17.f;
	if (me.pkMode)
		pill.border = Color(1.f, 0.4f, 0.35f, 0.6f + 0.3f * std::sin(m_Ctx.time * 4.f));
	r->DrawPanel(20.f, y, w, 34.f, pill);
	float x = 36.f;
	f.Draw(mode, x, TextTop(f, y, 34.f), me.pkMode ? Color::Rgb(255, 120, 110) : Color(0.75f, 0.75f, 0.8f));
	x += f.Measure(mode) + 18.f;
	m_Ctx.small.Draw(zone, x, TextTop(m_Ctx.small, y, 34.f), safe ? Color::Rgb(130, 200, 255) : Color::Rgb(255, 180, 120));
	x += m_Ctx.small.Measure(zone) + 18.f;
	m_Ctx.small.Draw(karma, x, TextTop(m_Ctx.small, y, 34.f), m_P.karma < 0 ? NameColor(me) : Color(0.85f, 0.85f, 0.9f));
	Keycap(m_Ctx, L"P", 20.f + w - 40.f, y + 4.f, 1.f);
}

// ---------------------------------------------------------------------------
// windows
// ---------------------------------------------------------------------------
void WorldScene::DrawStatWindow()
{
	Renderer* r = m_R;
	const float in = EaseOut(m_OverlayT / 0.25f);
	Dim(r, 0.55f * in);
	const StatLayout L = ComputeStatLayout();
	r->DrawPanel(L.x, L.y, L.w, L.h, WindowPanel(), in);

	int spent = 0;
	for (int a = 0; a < ATTR_COUNT; ++a)
		spent += m_Pending[a];
	const int available = m_P.points - spent;
	int preview[ATTR_COUNT];
	for (int a = 0; a < ATTR_COUNT; ++a)
		preview[a] = m_P.attr[a] + m_Pending[a];
	const DerivedStats now = m_P.Stats();
	const DerivedStats next = ComputeDerived(m_P.level, preview);

	// header
	const float x0 = L.x + 34.f;
	m_Ctx.title.Draw(L"캐릭터", x0, L.y + 18.f, Fade(INK, in));
	const std::wstring lv = L"Lv." + std::to_wstring(m_P.level);
	m_Ctx.title.Draw(lv, x0 + m_Ctx.title.Measure(L"캐릭터") + 16.f, L.y + 18.f, Fade(GOLD, in));
	const float need = (float)ExpToNext(m_P.level);
	Bar(r, x0 + 260.f, L.y + 44.f, 330.f, 16.f, m_P.exp / need, C_EXP_TOP, C_EXP_BOTTOM, in);
	const std::wstring ex = L"EXP " + std::to_wstring(m_P.exp) + L" / " + std::to_wstring((int)need);
	m_Ctx.tiny.Draw(ex, x0 + 604.f, L.y + 42.f, Fade(Color(0.85f, 0.85f, 0.88f), in));
	Keycap(m_Ctx, L"C", L.closeX - 36.f, L.closeY + 5.f, in);
	const bool hoverClose = m_Ctx.input.MouseInside() && Hit(m_Ctx.input.MouseX(), m_Ctx.input.MouseY(), L.closeX, L.closeY, L.closeSize, L.closeSize);
	PanelStyle xs;
	xs.radius = 10.f;
	xs.fillTop = xs.fillBottom = hoverClose ? Color(0.9f, 0.35f, 0.35f, 0.95f) : Color(1.f, 1.f, 1.f, 0.08f);
	xs.border = Color(1.f, 1.f, 1.f, 0.3f);
	xs.borderWidth = 1.f;
	xs.shadow.a = 0.f;
	r->DrawPanel(L.closeX, L.closeY, L.closeSize, L.closeSize, xs, in);
	m_Ctx.textBold.Draw(L"×", L.closeX + 11.f, TextTop(m_Ctx.textBold, L.closeY, L.closeSize), Fade(INK, in));
	r->DrawRect(L.x + 24.f, L.y + 96.f, L.w - 48.f, 1.f, Color(1.f, 0.9f, 0.7f, 0.18f * in));

	// left: attributes
	m_Ctx.smallBold.Draw(L"능력치", x0, L.y + 112.f, Fade(GOLD, in));
	const std::wstring pts = L"남은 포인트";
	const std::wstring ptsN = std::to_wstring(available);
	const float ptsRight = x0 + 426.f;
	m_Ctx.textBold.Draw(ptsN, ptsRight - m_Ctx.textBold.Measure(ptsN), L.y + 106.f, Fade(available > 0 ? C_EXP_TOP : Color(0.7f, 0.7f, 0.72f), in));
	m_Ctx.small.Draw(pts, ptsRight - m_Ctx.textBold.Measure(ptsN) - 10.f - m_Ctx.small.Measure(pts), L.y + 110.f, Fade(Color(0.85f, 0.85f, 0.88f), in));

	for (int a = 0; a < ATTR_COUNT; ++a)
	{
		const float ry = L.rowY[a];
		const bool sel = m_MenuRow == a;
		PanelStyle row;
		row.radius = 14.f;
		row.fillTop = sel ? Color(1.f, 0.9f, 0.6f, 0.14f) : Color(1.f, 1.f, 1.f, 0.05f);
		row.fillBottom = sel ? Color(1.f, 0.9f, 0.6f, 0.08f) : Color(1.f, 1.f, 1.f, 0.03f);
		row.border = sel ? Color(1.f, 0.85f, 0.5f, 0.8f) : Color(1.f, 1.f, 1.f, 0.08f);
		row.borderWidth = sel ? 2.f : 1.f;
		row.shadow.a = 0.f;
		r->DrawPanel(L.x + 24.f, ry, 446.f, 72.f, row, in);

		const AttrInfo& info = ATTRS[a];
		PanelStyle chip;
		chip.radius = 21.f;
		chip.fillTop = Lighten(info.color, 0.2f);
		chip.fillBottom = Darken(info.color, 0.15f);
		chip.border = Color(1.f, 1.f, 1.f, 0.4f);
		chip.borderWidth = 1.5f;
		chip.shadowSize = 3.f;
		r->DrawPanel(x0, ry + 15.f, 42.f, 42.f, chip, in);
		m_Ctx.textBold.Draw(info.letter, x0 + 21.f - m_Ctx.textBold.Measure(info.letter) * 0.5f, TextTop(m_Ctx.textBold, ry + 15.f, 42.f), Fade(INK, in));
		m_Ctx.textBold.Draw(info.name, x0 + 56.f, ry + 8.f, Fade(INK, in));
		m_Ctx.tiny.Draw(info.desc, x0 + 56.f, ry + 42.f, Fade(Color(0.72f, 0.72f, 0.76f), in));

		const std::wstring val = std::to_wstring(m_P.attr[a]);
		const float vx = x0 + 150.f;
		m_Ctx.number.Draw(val, vx + 60.f - m_Ctx.number.Measure(val), ry + 6.f, Fade(INK, in));
		if (m_Pending[a] > 0)
			m_Ctx.smallBold.Draw(L"+" + std::to_wstring(m_Pending[a]), vx + 66.f, ry + 12.f, Fade(C_GOOD, in));

		const bool canDec = m_Pending[a] > 0, canInc = available > 0;
		const float by = ry + L.btnY;
		auto smallBtn = [&](float bx, const wchar_t* label, bool enabled) {
			const bool hover = enabled && m_Ctx.input.MouseInside() && Hit(m_Ctx.input.MouseX(), m_Ctx.input.MouseY(), bx, by, L.btnSize, L.btnSize);
			PanelStyle b;
			b.radius = 9.f;
			b.fillTop = enabled ? (hover ? Color::Rgb(255, 234, 170) : Color(1.f, 1.f, 1.f, 0.14f)) : Color(1.f, 1.f, 1.f, 0.04f);
			b.fillBottom = enabled ? (hover ? Color::Rgb(236, 180, 90) : Color(1.f, 1.f, 1.f, 0.08f)) : Color(1.f, 1.f, 1.f, 0.03f);
			b.border = Color(1.f, 1.f, 1.f, enabled ? 0.35f : 0.1f);
			b.borderWidth = 1.f;
			b.shadow.a = 0.f;
			r->DrawPanel(bx, by, L.btnSize, L.btnSize, b, in);
			m_Ctx.textBold.Draw(label, bx + L.btnSize * 0.5f - m_Ctx.textBold.Measure(label) * 0.5f, TextTop(m_Ctx.textBold, by, L.btnSize),
				Fade(hover ? Color::Rgb(60, 36, 16) : (enabled ? INK : Color(0.45f, 0.45f, 0.5f)), in));
		};
		smallBtn(L.minusX, L"−", canDec);
		smallBtn(L.plusX, L"+", canInc);
	}
	Button(m_Ctx, L"초기화", L.resetX, L.actionY, L.actionW, L.actionH, m_MenuRow == 4, in, spent > 0);
	Button(m_Ctx, L"적용하기", L.applyX, L.actionY, L.actionW, L.actionH, m_MenuRow == 5, in, spent > 0);

	// right: derived stats with preview
	const float x1 = L.x + 500.f;
	r->DrawRect(L.x + 484.f, L.y + 112.f, 1.f, 404.f, Color(1.f, 0.9f, 0.7f, 0.14f * in));
	m_Ctx.smallBold.Draw(L"상세 능력치", x1, L.y + 112.f, Fade(GOLD, in));
	struct Row { const wchar_t* label; std::wstring cur, nxt; float delta; };
	const Row rows[] = {
		{ L"최대 체력", std::to_wstring(now.maxHp), std::to_wstring(next.maxHp), (float)(next.maxHp - now.maxHp) },
		{ L"공격력", std::to_wstring(now.attack), std::to_wstring(next.attack), (float)(next.attack - now.attack) },
		{ L"방어력", Fmt(L"%.1f", now.defense), Fmt(L"%.1f", next.defense), next.defense - now.defense },
		{ L"공격 속도", Fmt(L"%.0f%%", now.attackSpeed * 100.0), Fmt(L"%.0f%%", next.attackSpeed * 100.0), next.attackSpeed - now.attackSpeed },
		{ L"이동 속도", Fmt(L"%.0f%%", now.moveSpeed * 100.0), Fmt(L"%.0f%%", next.moveSpeed * 100.0), next.moveSpeed - now.moveSpeed },
		{ L"치명타 확률", Fmt(L"%.1f%%", now.critChance * 100.0), Fmt(L"%.1f%%", next.critChance * 100.0), next.critChance - now.critChance },
		{ L"치명타 피해", Fmt(L"%.0f%%", now.critDamage * 100.0), Fmt(L"%.0f%%", next.critDamage * 100.0), next.critDamage - now.critDamage },
		{ L"드롭률 보너스", Fmt(L"+%.0f%%", now.dropBonus * 100.0), Fmt(L"+%.0f%%", next.dropBonus * 100.0), next.dropBonus - now.dropBonus },
	};
	for (int i = 0; i < 8; ++i)
	{
		const float ry = L.y + 144.f + i * 34.f;
		if (i % 2 == 0)
			r->DrawRect(x1 - 8.f, ry - 2.f, 416.f, 32.f, Color(1.f, 1.f, 1.f, 0.03f * in));
		m_Ctx.small.Draw(rows[i].label, x1, ry + 3.f, Fade(Color(0.82f, 0.82f, 0.86f), in));
		m_Ctx.smallBold.Draw(rows[i].cur, x1 + 250.f - m_Ctx.smallBold.Measure(rows[i].cur), ry + 3.f, Fade(INK, in));
		if (rows[i].delta > 1e-4f)
		{
			m_Ctx.small.Draw(L"→", x1 + 262.f, ry + 3.f, Fade(Color(0.7f, 0.7f, 0.75f), in));
			m_Ctx.smallBold.Draw(rows[i].nxt, x1 + 296.f, ry + 3.f, Fade(C_GOOD, in));
		}
	}

	m_Ctx.smallBold.Draw(L"소지품", x1, L.y + 424.f, Fade(GOLD, in));
	const std::wstring gold = L"골드  " + std::to_wstring(m_P.gold);
	m_Ctx.smallBold.Draw(gold, x1 + 408.f - m_Ctx.smallBold.Measure(gold), L.y + 424.f, Fade(C_EXP_TOP, in));
	const float slot = 58.f, gap = 9.f;
	int hovered = -1;
	for (int i = 0; i < 6; ++i)
	{
		const float sx = x1 + i * (slot + gap), sy = L.y + 454.f;
		PanelStyle s;
		s.radius = 10.f;
		s.fillTop = Color(1.f, 1.f, 1.f, 0.07f);
		s.fillBottom = Color(1.f, 1.f, 1.f, 0.03f);
		s.border = Color(1.f, 1.f, 1.f, 0.14f);
		s.borderWidth = 1.f;
		s.shadow.a = 0.f;
		r->DrawPanel(sx, sy, slot, slot, s, in);
		if (i >= (int)m_P.inventory.size())
			continue;
		const InventorySlot& inv = m_P.inventory[i];
		const ItemDef* item = m_Ctx.rpg.Item(inv.item);
		if (!item)
			continue;
		if (const Sprite* icon = m_Ctx.atlas.Find(item->icon))
		{
			const float sc = std::min(1.f, 42.f / std::max(icon->w, icon->h));
			m_Ctx.atlas.Draw(r, icon, sx + slot * 0.5f, sy + slot * 0.5f + (icon->ay - icon->h * 0.5f) * sc, Color(1.f, 1.f, 1.f, in), false, sc);
		}
		const std::wstring c = std::to_wstring(inv.count);
		TextOutlined(m_Ctx.tiny, c, sx + slot - 6.f - m_Ctx.tiny.Measure(c), sy + slot - 20.f, Fade(INK, in), Fade(Color(0, 0, 0), 0.9f * in), 1.5f);
		if (m_Ctx.input.MouseInside() && Hit(m_Ctx.input.MouseX(), m_Ctx.input.MouseY(), sx, sy, slot, slot))
			hovered = i;
	}

	const std::wstring hint = L"W/S 선택   A/D 조절   SPACE 결정   마우스로도 조작할 수 있습니다   C/ESC 닫기";
	m_Ctx.tiny.Draw(hint, L.x + L.w * 0.5f - m_Ctx.tiny.Measure(hint) * 0.5f, L.y + L.h - 26.f, Fade(Color(0.65f, 0.65f, 0.7f), in));

	if (hovered >= 0)
	{
		const ItemDef* item = m_Ctx.rpg.Item(m_P.inventory[hovered].item);
		const float tw = std::max(m_Ctx.smallBold.Measure(item->name), m_Ctx.tiny.Measure(item->desc)) + 28.f;
		const float tx = std::min(m_Ctx.input.MouseX() + 16.f, m_R->Width() - tw - 10.f), ty = m_Ctx.input.MouseY() - 70.f;
		PanelStyle tip = DarkPanel();
		tip.radius = 10.f;
		r->DrawPanel(tx, ty, tw, 58.f, tip);
		m_Ctx.smallBold.Draw(item->name, tx + 14.f, ty + 8.f, GOLD);
		m_Ctx.tiny.Draw(item->desc, tx + 14.f, ty + 34.f, INK);
	}
}

void WorldScene::DrawPauseMenu()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float in = EaseOut(m_OverlayT / 0.2f);
	Dim(r, 0.55f * in);
	const float pw = 440.f, ph = 330.f;
	const float px = std::floor((W - pw) * 0.5f), py = std::floor(H * 0.5f - 150.f);
	r->DrawPanel(px, py, pw, ph, WindowPanel(), in);
	const std::wstring title = L"일시 정지";
	m_Ctx.title.Draw(title, W * 0.5f - m_Ctx.title.Measure(title) * 0.5f, py + 20.f, Fade(INK, in));
	const wchar_t* labels[PAUSE_ROWS] = { L"계속하기", L"햇살마을로 귀환", L"타이틀로 돌아가기" };
	const float top = H * 0.5f - 60.f;
	for (int i = 0; i < PAUSE_ROWS; ++i)
	{
		float x, y, w, h;
		MenuRect(r, i, top, x, y, w, h);
		Button(m_Ctx, labels[i], x, y, w, h, m_MenuRow == i, in);
	}
	const std::wstring note = L"다섯 마을 · 주민 " + std::to_wstring(m_Npcs.size()) + L"명  ·  캐릭터 성장은 유지됩니다";
	m_Ctx.tiny.Draw(note, W * 0.5f - m_Ctx.tiny.Measure(note) * 0.5f, py + ph - 30.f, Fade(Color(0.65f, 0.65f, 0.7f), in));
}

void WorldScene::DrawResult()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float in = EaseOut(m_OverlayT / 0.45f);
	Dim(r, 0.6f * in);
	const float pw = 780.f, ph = 580.f;
	const float px = std::floor((W - pw) * 0.5f), py = std::floor((H - ph) * 0.5f + (1.f - in) * 24.f);

	FxParams glow;
	glow.type = FxType::Glow;
	glow.cx = W * 0.5f;
	glow.cy = py + 40.f;
	glow.rx = 420.f;
	glow.ry = 120.f;
	glow.color = Color(1.f, 0.8f, 0.4f, 0.35f * in);
	glow.color2 = glow.color;
	r->DrawFx(glow);
	r->DrawPanel(px, py, pw, ph, WindowPanel(), in);

	const std::wstring title = L"레벨 1 클리어!";
	TextOutlined(m_Ctx.huge, title, std::floor(W * 0.5f - m_Ctx.huge.Measure(title) * 0.5f), py + 18.f, Fade(Color::Rgb(255, 222, 120), in),
		Fade(Color::Rgb(100, 50, 10), in), 3.f);
	const std::wstring sub = L"뒷산의 몬스터를 물리치고 한층 강해졌습니다";
	m_Ctx.small.Draw(sub, W * 0.5f - m_Ctx.small.Measure(sub) * 0.5f, py + 124.f, Fade(Color(0.88f, 0.86f, 0.82f), in));

	auto rowA = [&](int i) { return in * EaseOut((m_OverlayT - 0.3f - i * 0.08f) / 0.3f); };
	PanelStyle card;
	card.radius = 14.f;
	card.fillTop = Color(1.f, 1.f, 1.f, 0.06f);
	card.fillBottom = Color(1.f, 1.f, 1.f, 0.03f);
	card.border = Color(1.f, 1.f, 1.f, 0.08f);
	card.borderWidth = 1.f;
	card.shadow.a = 0.f;

	// left card: hunting record
	const float cx = px + 30.f, cy = py + 166.f, cw = 350.f, chh = 312.f;
	r->DrawPanel(cx, cy, cw, chh, card, rowA(0));
	m_Ctx.smallBold.Draw(L"사냥 기록", cx + 18.f, cy + 14.f, Fade(GOLD, rowA(0)));
	wchar_t buf[64];
	const int secs = (int)m_PlayTime;
	swprintf_s(buf, L"%d분 %02d초", secs / 60, secs % 60);
	int line = 0;
	auto kv = [&](const std::wstring& k, const std::wstring& v, const Sprite* icon) {
		const float a = rowA(line + 1);
		const float ly = cy + 48.f + line * 35.f;
		float tx = cx + 18.f;
		if (icon)
		{
			const float sc = std::min(0.5f, 30.f / std::max(icon->w, icon->h));
			m_Ctx.atlas.Draw(r, icon, tx + 14.f, ly + 14.f + (icon->ay - icon->h * 0.5f) * sc, Color(1.f, 1.f, 1.f, a), false, sc);
			tx += 34.f;
		}
		m_Ctx.small.Draw(k, tx, ly + 3.f, Fade(Color(0.82f, 0.82f, 0.86f), a));
		m_Ctx.smallBold.Draw(v, cx + cw - 18.f - m_Ctx.smallBold.Measure(v), ly + 3.f, Fade(INK, a));
		++line;
	};
	kv(L"플레이 시간", buf, nullptr);
	for (const std::string& id : m_Ctx.rpg.MonsterOrder())
	{
		auto it = m_Kills.find(id);
		const MonsterDef* def = m_Ctx.rpg.Monster(id);
		if (it == m_Kills.end() || !def)
			continue;
		kv(def->name, std::to_wstring(it->second) + L"마리", m_Ctx.atlas.Find(def->sprite + "_idle_0"));
	}
	kv(L"획득 골드", std::to_wstring(m_GoldEarned) + L" G", m_Ctx.atlas.Find("item_coin"));
	kv(L"획득 아이템", std::to_wstring(m_ItemsEarned) + L"개", m_Ctx.atlas.Find("item_jelly"));

	// right card: final stats
	const float rx = px + 400.f;
	r->DrawPanel(rx, cy, cw, chh, card, rowA(1));
	m_Ctx.smallBold.Draw(L"최종 능력치", rx + 18.f, cy + 14.f, Fade(GOLD, rowA(1)));
	const DerivedStats st = m_P.Stats();
	const std::wstring lv = L"Lv." + std::to_wstring(m_P.level);
	m_Ctx.title.Draw(lv, rx + 18.f, cy + 40.f, Fade(Color::Rgb(255, 222, 120), rowA(2)));
	for (int a = 0; a < ATTR_COUNT; ++a)
	{
		const float ax = rx + 18.f + (a % 2) * 160.f, ay = cy + 110.f + (a / 2) * 44.f;
		PanelStyle chip;
		chip.radius = 15.f;
		chip.fillTop = Lighten(ATTRS[a].color, 0.2f);
		chip.fillBottom = Darken(ATTRS[a].color, 0.15f);
		chip.shadow.a = 0.f;
		r->DrawPanel(ax, ay, 30.f, 30.f, chip, rowA(2 + a));
		m_Ctx.smallBold.Draw(ATTRS[a].letter, ax + 15.f - m_Ctx.smallBold.Measure(ATTRS[a].letter) * 0.5f, TextTop(m_Ctx.smallBold, ay, 30.f), Fade(INK, rowA(2 + a)));
		m_Ctx.small.Draw(ATTRS[a].name, ax + 40.f, ay + 4.f, Fade(Color(0.82f, 0.82f, 0.86f), rowA(2 + a)));
		const std::wstring v = std::to_wstring(m_P.attr[a]);
		m_Ctx.smallBold.Draw(v, ax + 130.f - m_Ctx.smallBold.Measure(v), ay + 4.f, Fade(INK, rowA(2 + a)));
	}
	const std::wstring derived = L"체력 " + std::to_wstring(st.maxHp) + L"   공격력 " + std::to_wstring(st.attack) +
		L"   치명타 " + Fmt(L"%.0f%%", st.critChance * 100.0);
	m_Ctx.small.Draw(derived, rx + 18.f, cy + 250.f, Fade(Color(0.9f, 0.88f, 0.8f), rowA(6)));
	const std::wstring chests = L"보물상자 " + std::to_wstring(m_ChestsOpened) + L" / " + std::to_wstring(m_Chests.size());
	m_Ctx.small.Draw(chests, rx + 18.f, cy + 278.f, Fade(Color(0.9f, 0.88f, 0.8f), rowA(6)));

	if (m_OverlayT > 0.9f)
	{
		const float a = Clamp01((m_OverlayT - 0.9f) / 0.3f);
		const wchar_t* labels[RESULT_BUTTONS] = { L"계속 탐험하기", L"햇살마을로 귀환", L"타이틀로" };
		for (int i = 0; i < RESULT_BUTTONS; ++i)
		{
			float bx, by, bw, bh;
			ResultButtonRect(px, py, pw, ph, i, bx, by, bw, bh);
			Button(m_Ctx, labels[i], bx, by, bw, bh, m_MenuRow == i, a);
		}
	}
}

// ---------------------------------------------------------------------------
// shop (trust-linked economy)
// ---------------------------------------------------------------------------
bool WorldScene::IsShopkeeper(const Npc& n) const
{
	return n.id == "sohee" || n.id == "geumbok" || n.role == NpcRole::Merchant;
}

float WorldScene::ShopBuyMult() const
{
	if (m_ShopVillage < 0 || m_ShopVillage >= m_Rumors.VillageCount())
		return 1.f;
	const float trust = m_Rumors.Mood(m_ShopVillage).trust;
	float mult = trust < 40.f ? 1.35f : (trust >= 65.f ? 0.80f : 1.00f);
	if (m_ShopNpc >= 0 && m_ShopNpc < (int)m_Npcs.size())
	{
		const Npc& n = m_Npcs[m_ShopNpc];
		if (n.special && n.affinity >= 20)
			mult *= 0.95f;
	}
	return mult;
}

float WorldScene::ShopSellMult() const
{
	if (m_ShopVillage < 0 || m_ShopVillage >= m_Rumors.VillageCount())
		return 1.f;
	const float trust = m_Rumors.Mood(m_ShopVillage).trust;
	return trust < 40.f ? 0.75f : (trust >= 65.f ? 1.20f : 1.00f);
}

void WorldScene::OpenShop(int npcIdx)
{
	if (npcIdx < 0 || npcIdx >= (int)m_Npcs.size())
		return;
	const Npc& n = m_Npcs[npcIdx];
	const int v = n.village;
	const float trust = v >= 0 && v < m_Rumors.VillageCount() ? m_Rumors.Mood(v).trust : 50.f;
	if (trust < 25.f)
	{
		const Actor& a = m_Actors[n.actor];
		m_Toasts.Push(m_Def.villages[v].name + L" 평판이 낮아 거래를 거부당했습니다", Color::Rgb(255, 130, 120));
		m_Dialogue.StartLine(n.special ? n.id : "", n.special ? L"" : a.name, n.special ? Color() : RoleColor(n.role),
			"worried", L"…당신과는 거래하지 않겠습니다. 요즘 마을 사람들 이야기가 어떤지 아시잖아요.");
		JsonWriter e = m_Ctx.monitor.BeginEvent("shop.refused");
		e.Field("zone", "village." + m_Def.villages[v].id).Field("npc", n.id).Field("trust", (double)trust);
		m_Ctx.monitor.Send(e);
		return;
	}
	m_Dialogue.Close();
	m_Overlay = Overlay::Shop;
	m_OverlayT = 0.f;
	m_MenuRow = 0;
	m_RowAnim = 0.f;
	m_ShopSellMode = false;
	m_ShopNpc = npcIdx;
	m_ShopVillage = v;
}

void WorldScene::CloseShop()
{
	m_Overlay = Overlay::None;
	if (m_ShopNpc >= 0 && m_ShopNpc < (int)m_Npcs.size() && m_Npcs[m_ShopNpc].task == NpcTask::Talk)
	{
		m_Npcs[m_ShopNpc].task = NpcTask::Idle;
		m_Npcs[m_ShopNpc].taskT = 1.f + Rand01() * 2.f;
	}
	m_ShopNpc = -1;
	m_TalkNpc = -1;
}

std::vector<WorldScene::ShopRow> WorldScene::BuildShopRows() const
{
	std::vector<ShopRow> rows;
	if (!m_ShopSellMode)
	{
		static const char* const BUY_IDS[] = { "potion", "herbal_tea", "manual" };
		const float mult = ShopBuyMult();
		for (const char* id : BUY_IDS)
		{
			const ItemDef* def = m_Ctx.rpg.Item(id);
			if (!def || def->price <= 0)
				continue;
			const int p = std::max(1, (int)std::lround(def->price * mult));
			rows.push_back({ id, p, m_P.Count(id) });
		}
		return rows;
	}
	const float mult = ShopSellMult();
	for (const InventorySlot& inv : m_P.inventory)
	{
		if (inv.count <= 0)
			continue;
		const ItemDef* def = m_Ctx.rpg.Item(inv.item);
		if (!def || def->price <= 0)
			continue;
		const int base = def->kind == ItemKind::Material ? def->price : std::max(1, def->price / 2);
		const int p = std::max(1, (int)std::lround(base * mult));
		rows.push_back({ inv.item, p, inv.count });
	}
	return rows;
}

void WorldScene::ExecuteShopAction(int row)
{
	const std::vector<ShopRow> rows = BuildShopRows();
	if (row < 0 || row >= (int)rows.size())
		return;
	const ShopRow& sr = rows[row];
	const ItemDef* def = m_Ctx.rpg.Item(sr.item);
	if (!def)
		return;
	const float trust = m_ShopVillage >= 0 && m_ShopVillage < m_Rumors.VillageCount() ? m_Rumors.Mood(m_ShopVillage).trust : 50.f;

	if (!m_ShopSellMode)
	{
		if (m_P.gold < sr.price)
		{
			m_Toasts.Push(L"골드가 부족합니다", Color::Rgb(240, 140, 120));
			return;
		}
		if (sr.item == "herbal_tea")
		{
			const int maxHp = m_P.Stats().maxHp;
			if (m_P.hp >= (float)maxHp)
			{
				m_Toasts.Push(L"이미 체력이 가득합니다", Color::Rgb(200, 200, 220));
				return;
			}
			m_P.gold -= sr.price;
			m_P.hp = (float)maxHp;
			m_Toasts.Push(def->name + L"을(를) 마셔 체력을 모두 회복했습니다", C_GOOD, m_Ctx.atlas.Find(def->icon));
			Burst(Me().x, Me().y, 30.f, 16, C_GOOD, 3.f, 2.8f);
		}
		else if (sr.item == "manual")
		{
			m_P.gold -= sr.price;
			++m_P.points;
			m_Toasts.Push(def->name + L" 효과로 스탯 포인트 +1!", C_EXP_TOP, m_Ctx.atlas.Find(def->icon));
			Burst(Me().x, Me().y, 35.f, 20, C_EXP_TOP, 3.5f, 3.f);
		}
		else
		{
			m_P.gold -= sr.price;
			m_P.AddItem(sr.item, 1);
			m_Toasts.Push(def->name + L" 구매 (-" + std::to_wstring(sr.price) + L" G)", Color::Rgb(150, 210, 255), m_Ctx.atlas.Find(def->icon));
		}
		if (m_ShopVillage >= 0)
		{
			JsonWriter e = m_Ctx.monitor.BeginEvent("shop.trade");
			e.Field("zone", "village." + m_Def.villages[m_ShopVillage].id).Field("kind", "buy")
				.Field("item", sr.item).Field("price", sr.price).Field("trust", (double)trust);
			m_Ctx.monitor.Send(e);
		}
	}
	else
	{
		if (!m_P.Consume(sr.item))
			return;
		m_P.gold += sr.price;
		m_GoldEarned += sr.price;
		m_Toasts.Push(def->name + L" 판매 (+" + std::to_wstring(sr.price) + L" G)", C_EXP_TOP, m_Ctx.atlas.Find("item_coin"));
		if (m_ShopVillage >= 0)
		{
			JsonWriter e = m_Ctx.monitor.BeginEvent("shop.trade");
			e.Field("zone", "village." + m_Def.villages[m_ShopVillage].id).Field("kind", "sell")
				.Field("item", sr.item).Field("price", sr.price).Field("trust", (double)trust);
			m_Ctx.monitor.Send(e);
		}
	}
}

void WorldScene::DrawShopWindow()
{
	Renderer* r = m_R;
	const float in = EaseOut(m_OverlayT / 0.25f);
	Dim(r, 0.55f * in);
	const float pw = 760.f, ph = 560.f;
	const float px = std::floor((r->Width() - pw) * 0.5f);
	const float py = std::floor((r->Height() - ph) * 0.5f + (1.f - in) * 20.f);
	r->DrawPanel(px, py, pw, ph, WindowPanel(), in);

	const bool isSohee = m_ShopNpc >= 0 && m_ShopNpc < (int)m_Npcs.size() && m_Npcs[m_ShopNpc].id == "sohee";
	const std::wstring vName = (m_ShopVillage >= 0 && m_ShopVillage < (int)m_Def.villages.size())
		? m_Def.villages[m_ShopVillage].name : std::wstring(L"마을");
	const std::wstring title = isSohee ? L"햇살상회" : (vName + L" 상점");
	m_Ctx.title.Draw(title, px + 34.f, py + 18.f, Fade(INK, in));

	const float trust = m_ShopVillage >= 0 && m_ShopVillage < m_Rumors.VillageCount() ? m_Rumors.Mood(m_ShopVillage).trust : 50.f;
	const std::wstring trustTxt = trust >= 65.f ? L"우호 · 20% 할인" : (trust >= 40.f ? L"평판 보통 · 정가" : L"경계 · +35% 할증");
	const Color trustCol = trust >= 65.f ? C_GOOD : (trust >= 40.f ? Color(0.75f, 0.85f, 1.f) : Color::Rgb(255, 160, 120));
	const float pillX = px + 48.f + m_Ctx.title.Measure(title);
	const float pillW = m_Ctx.smallBold.Measure(trustTxt) + 22.f;
	PanelStyle tp;
	tp.radius = 12.f;
	tp.fillTop = tp.fillBottom = Color(trustCol.r, trustCol.g, trustCol.b, 0.16f);
	tp.border = Color(trustCol.r, trustCol.g, trustCol.b, 0.55f);
	tp.borderWidth = 1.f;
	tp.shadow.a = 0.f;
	r->DrawPanel(pillX, py + 28.f, pillW, 28.f, tp, in);
	m_Ctx.smallBold.Draw(trustTxt, pillX + 11.f, TextTop(m_Ctx.smallBold, py + 28.f, 28.f), Fade(trustCol, in));

	const float closeX = px + pw - 54.f, closeY = py + 20.f, closeSize = 36.f;
	const std::wstring goldStr = std::to_wstring(m_P.gold) + L" G";
	m_Ctx.textBold.Draw(goldStr, closeX - 24.f - m_Ctx.textBold.Measure(goldStr), py + 26.f, Fade(C_EXP_TOP, in));

	const bool hoverClose = m_Ctx.input.MouseInside() && Hit(m_Ctx.input.MouseX(), m_Ctx.input.MouseY(), closeX, closeY, closeSize, closeSize);
	PanelStyle xs;
	xs.radius = 10.f;
	xs.fillTop = xs.fillBottom = hoverClose ? Color(0.9f, 0.35f, 0.35f, 0.95f) : Color(1.f, 1.f, 1.f, 0.08f);
	xs.border = Color(1.f, 1.f, 1.f, 0.3f);
	xs.borderWidth = 1.f;
	xs.shadow.a = 0.f;
	r->DrawPanel(closeX, closeY, closeSize, closeSize, xs, in);
	m_Ctx.textBold.Draw(L"×", closeX + 11.f, TextTop(m_Ctx.textBold, closeY, closeSize), Fade(INK, in));
	r->DrawRect(px + 24.f, py + 74.f, pw - 48.f, 1.f, Color(1.f, 0.9f, 0.7f, 0.16f * in));

	// tabs: buy / sell
	const float tabY = py + 88.f, tabW = 156.f, tabH = 38.f;
	Button(m_Ctx, L"구매하기", px + 34.f, tabY, tabW, tabH, !m_ShopSellMode, in);
	Button(m_Ctx, L"판매하기", px + 202.f, tabY, tabW, tabH, m_ShopSellMode, in);

	const std::vector<ShopRow> rows = BuildShopRows();
	if (rows.empty())
	{
		const std::wstring emptyMsg = m_ShopSellMode ? L"판매할 수 있는 물건이 없습니다." : L"준비된 물건이 없습니다.";
		m_Ctx.text.Draw(emptyMsg, px + pw * 0.5f - m_Ctx.text.Measure(emptyMsg) * 0.5f, py + 260.f, Fade(Color(0.75f, 0.75f, 0.8f), in));
	}
	for (size_t i = 0; i < rows.size() && i < 6; ++i)
	{
		const ShopRow& sr = rows[i];
		const ItemDef* def = m_Ctx.rpg.Item(sr.item);
		if (!def)
			continue;
		const float ry = py + 140.f + i * 64.f;
		const bool sel = m_MenuRow == (int)i;
		const bool afford = m_ShopSellMode || m_P.gold >= sr.price;
		PanelStyle row;
		row.radius = 12.f;
		row.fillTop = sel ? Color(1.f, 0.9f, 0.6f, 0.14f) : Color(1.f, 1.f, 1.f, 0.05f);
		row.fillBottom = sel ? Color(1.f, 0.9f, 0.6f, 0.08f) : Color(1.f, 1.f, 1.f, 0.03f);
		row.border = sel ? Color(1.f, 0.85f, 0.5f, 0.8f) : Color(1.f, 1.f, 1.f, 0.09f);
		row.borderWidth = sel ? 2.f : 1.f;
		row.shadow.a = 0.f;
		r->DrawPanel(px + 34.f, ry, pw - 68.f, 58.f, row, in);

		if (const Sprite* icon = m_Ctx.atlas.Find(def->icon))
		{
			const float sc = std::min(1.f, 38.f / std::max(icon->w, icon->h));
			m_Ctx.atlas.Draw(r, icon, px + 66.f, ry + 29.f + (icon->ay - icon->h * 0.5f) * sc, Color(1.f, 1.f, 1.f, in), false, sc);
		}
		m_Ctx.textBold.Draw(def->name, px + 98.f, ry + 6.f, Fade(afford ? INK : Color(0.65f, 0.65f, 0.7f), in));
		m_Ctx.tiny.Draw(def->desc, px + 98.f, ry + 34.f, Fade(Color(0.75f, 0.75f, 0.8f), in));

		if (sr.owned > 0)
		{
			const std::wstring own = L"보유 " + std::to_wstring(sr.owned);
			m_Ctx.small.Draw(own, px + pw - 190.f - m_Ctx.small.Measure(own), TextTop(m_Ctx.small, ry, 58.f), Fade(Color(0.8f, 0.82f, 0.86f), in));
		}
		const std::wstring priceTxt = (m_ShopSellMode ? L"+" : L"") + std::to_wstring(sr.price) + L" G";
		m_Ctx.textBold.Draw(priceTxt, px + pw - 52.f - m_Ctx.textBold.Measure(priceTxt), TextTop(m_Ctx.textBold, ry, 58.f),
			Fade(afford ? C_EXP_TOP : Color(0.9f, 0.45f, 0.42f), in));
	}

	const std::wstring hint = L"W/S 선택   A/D 구매·판매 전환   SPACE·클릭 거래   ESC 닫기";
	m_Ctx.tiny.Draw(hint, px + pw * 0.5f - m_Ctx.tiny.Measure(hint) * 0.5f, py + ph - 26.f, Fade(Color(0.65f, 0.65f, 0.7f), in));
}

// ---------------------------------------------------------------------------
// quest log (L): favours in hand, ready to report, and done
// ---------------------------------------------------------------------------
void WorldScene::DrawQuestLog()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float in = EaseOut(m_OverlayT / 0.25f);
	Dim(r, 0.55f * in);
	const float w = std::min(820.f, W - 60.f), h = std::min(640.f, H - 60.f);
	const float x = std::floor((W - w) * 0.5f), y = std::floor((H - h) * 0.5f);
	r->DrawPanel(x, y, w, h, WindowPanel(), in);

	const float x0 = x + 34.f;
	m_Ctx.title.Draw(L"부탁", x0, y + 18.f, Fade(INK, in));
	m_Ctx.small.Draw(ClockText(), x0 + m_Ctx.title.Measure(L"부탁") + 18.f, y + 34.f, Fade(Color(0.75f, 0.75f, 0.8f), in));
	Keycap(m_Ctx, L"L", x + w - 60.f, y + 26.f, in);
	r->DrawRect(x + 24.f, y + 80.f, w - 48.f, 1.f, Color(1.f, 0.9f, 0.7f, 0.18f * in));

	// ready to report first, then in progress, then done
	std::vector<int> order;
	for (int pass = 0; pass < 3; ++pass)
		for (size_t q = 0; q < m_Quests.size(); ++q)
		{
			const int st = m_Quests[q].state;
			if ((pass == 0 && st == QUEST_READY) || (pass == 1 && st == QUEST_ACTIVE) || (pass == 2 && st == QUEST_DONE))
				order.push_back((int)q);
		}
	int available = 0;
	for (size_t q = 0; q < m_Quests.size(); ++q)
		if (QuestAvailable((int)q))
			++available;

	auto drawIcon = [&](const std::string& itemId, float cx, float cy, float box, float alpha) {
		const ItemDef* item = m_Ctx.rpg.Item(itemId);
		const Sprite* s = item ? m_Ctx.atlas.Find(item->icon) : nullptr;
		if (!s)
			return false;
		const float sc = std::min(1.f, box / std::max(s->w, s->h));
		m_Ctx.atlas.Draw(r, s, cx, cy + (s->ay - s->h * 0.5f) * sc, Color(1.f, 1.f, 1.f, alpha), false, sc);
		return true;
	};
	auto chip = [&](const wchar_t* label, Color fill, float cx, float cy) {
		PanelStyle c;
		c.radius = 11.f;
		c.fillTop = c.fillBottom = fill;
		c.shadow.a = 0.f;
		const float cw = m_Ctx.tiny.Measure(label) + 18.f;
		r->DrawPanel(cx, cy, cw, 22.f, c, in);
		m_Ctx.tiny.Draw(label, cx + 9.f, TextTop(m_Ctx.tiny, cy, 22.f), Fade(Color::Rgb(30, 24, 16), in));
	};

	float ry = y + 96.f;
	const float bottom = y + h - 62.f;
	int shown = 0;
	for (int q : order)
	{
		const QuestDef& d = m_Def.quests[q];
		const int st = m_Quests[q].state;
		const bool done = st == QUEST_DONE;
		const float rowH = done ? 42.f : 72.f;
		if (ry + rowH > bottom)
			break;
		++shown;
		PanelStyle row = DarkPanel();
		row.radius = 12.f;
		row.fillTop = row.fillBottom = st == QUEST_READY ? Color(0.36f, 0.28f, 0.12f, 0.75f) : Color(1.f, 1.f, 1.f, done ? 0.03f : 0.06f);
		row.border = st == QUEST_READY ? Color(1.f, 0.82f, 0.45f, 0.8f) : Color(1.f, 1.f, 1.f, 0.08f);
		row.borderWidth = 1.f;
		row.shadow.a = 0.f;
		r->DrawPanel(x + 24.f, ry, w - 48.f, rowH - 8.f, row, in);

		const float tx = x + 40.f;
		if (st == QUEST_READY)
			chip(L"보고 가능", Color::Rgb(255, 206, 110), tx, ry + 10.f);
		else if (st == QUEST_ACTIVE)
			chip(L"진행 중", Color::Rgb(140, 190, 240), tx, ry + 10.f);
		else
			chip(L"완료", Color::Rgb(150, 150, 160), tx, ry + 8.f);

		const int giver = NpcById(d.giver);
		const std::wstring where = giver >= 0 ? m_Def.villages[m_Npcs[giver].village].name : std::wstring();
		m_Ctx.textBold.Draw(d.title, tx + 100.f, ry + (done ? 6.f : 8.f), Fade(done ? Color(0.65f, 0.65f, 0.7f) : INK, in));
		if (!done)
		{
			const std::wstring sub = SpeakerName(d.giver) + (where.empty() ? std::wstring() : L" · " + where) + L"   " + QuestProgressText(q);
			m_Ctx.small.Draw(sub, tx + 100.f, ry + 38.f, Fade(Color(0.78f, 0.78f, 0.84f), in));
		}

		// rewards (right aligned): item icon × n, EXP, gold
		float rx = x + w - 44.f;
		auto rightText = [&](const std::wstring& t, Color c) {
			rx -= m_Ctx.smallBold.Measure(t);
			m_Ctx.smallBold.Draw(t, rx, ry + (done ? 10.f : 14.f), Fade(c, done ? 0.5f * in : in));
			rx -= 14.f;
		};
		if (d.gold > 0)
			rightText(std::to_wstring(d.gold) + L" G", GOLD);
		if (d.exp > 0)
			rightText(L"EXP " + std::to_wstring(d.exp), C_EXP_TOP);
		if (!d.item.empty() && d.itemCount > 0)
		{
			rightText(L"×" + std::to_wstring(d.itemCount), INK);
			if (drawIcon(d.item, rx - 14.f, ry + (done ? 20.f : 24.f), 30.f, done ? 0.5f * in : in))
				rx -= 34.f;
		}
		// what a "bring" favour asks for, next to its progress
		if (!done && d.kind == "bring")
			drawIcon(d.target, x + w - 60.f, ry + 48.f, 22.f, in);
		ry += rowH;
	}

	std::wstring foot;
	if (order.empty())
		foot = L"아직 맡은 부탁이 없습니다. 마을의 이름 있는 이웃에게 인사해 보세요.";
	else if (shown < (int)order.size())
		foot = L"…외 " + std::to_wstring(order.size() - shown) + L"개";
	if (available > 0)
		foot += (foot.empty() ? L"" : L"   ") + std::wstring(L"지금 받을 수 있는 부탁 ") + std::to_wstring(available) + L"개";
	if (!foot.empty())
		m_Ctx.small.Draw(foot, x0, y + h - 44.f, Fade(Color(0.75f, 0.75f, 0.8f), in));
}

void WorldScene::DrawWorldGate()
{
	Renderer* r = m_R;
	const float W = (float)r->Width(), H = (float)r->Height();
	const float in = EaseOut(m_OverlayT / 0.25f);
	Dim(r, 0.55f * in);
	const int n = (int)m_Worlds.size();
	const float rowH = 78.f;
	const float w = std::min(760.f, W - 60.f), h = std::min(H - 60.f, 150.f + n * (rowH + 10.f) + 70.f);
	const float x = std::floor((W - w) * 0.5f), y = std::floor((H - h) * 0.5f + (1.f - in) * 16.f);
	r->DrawPanel(x, y, w, h, WindowPanel(), in);

	const float x0 = x + 34.f;
	m_Ctx.title.Draw(L"햇살마을 정류장", x0, y + 18.f, Fade(INK, in));
	const std::wstring sub = L"다른 사람이 만든 월드로 가는 버스";
	m_Ctx.small.Draw(sub, x0 + m_Ctx.title.Measure(L"햇살마을 정류장") + 18.f, y + 34.f, Fade(Color(0.75f, 0.75f, 0.8f), in));
	r->DrawRect(x + 24.f, y + 80.f, w - 48.f, 1.f, Color(1.f, 0.9f, 0.7f, 0.18f * in));

	PanelStyle card;
	card.radius = 14.f;
	card.shadowSize = 3.f;
	float ry = y + 98.f;
	for (int i = 0; i < n; ++i, ry += rowH + 10.f)
	{
		const WorldEntry& e = m_Worlds[i];
		const bool sel = m_MenuRow == i;
		card.fillTop = sel ? Color::Rgb(255, 236, 190) : Color::Rgb(58, 62, 84);
		card.fillBottom = sel ? Color::Rgb(236, 196, 120) : Color::Rgb(40, 44, 62);
		card.border = sel ? Color::Rgb(255, 250, 230) : Color(1.f, 1.f, 1.f, 0.12f);
		card.borderWidth = sel ? 2.f : 1.f;
		r->DrawPanel(x + 24.f, ry, w - 48.f, rowH, card, in);
		const Color ink = sel ? Color::Rgb(70, 40, 16) : INK;
		const Color soft = sel ? Color::Rgb(110, 76, 40) : Color(0.72f, 0.72f, 0.78f);
		m_Ctx.textBold.Draw(e.name, x + 46.f, ry + 10.f, Fade(ink, in));
		if (!e.author.empty() && e.author != L"-")
			m_Ctx.small.Draw(L"by " + e.author, x + 54.f + m_Ctx.textBold.Measure(e.name), ry + 16.f, Fade(soft, in));
		m_Ctx.small.Draw(e.description, x + 46.f, ry + 46.f, Fade(soft, in));
		const std::wstring tag = e.here ? L"지금 여기" : e.available ? L"출발 가능" : L"연결 전";
		const Color tagCol = e.here ? Color::Rgb(120, 200, 140) : e.available ? Color::Rgb(120, 180, 255) : Color::Rgb(170, 160, 150);
		PanelStyle pill;
		pill.radius = 12.f;
		pill.fillTop = tagCol;
		pill.fillBottom = Color(tagCol.r * 0.8f, tagCol.g * 0.8f, tagCol.b * 0.8f, 1.f);
		pill.shadowSize = 2.f;
		const float tw = m_Ctx.smallBold.Measure(tag) + 24.f;
		r->DrawPanel(x + w - 48.f - tw - 14.f, ry + 24.f, tw, 30.f, pill, in);
		m_Ctx.smallBold.Draw(tag, x + w - 48.f - tw - 2.f, TextTop(m_Ctx.smallBold, ry + 24.f, 30.f), Fade(Color::Rgb(30, 30, 36), in));
	}
	float bx, by, bw, bh;
	bw = 240.f;
	bh = 48.f;
	bx = std::floor(W * 0.5f - bw * 0.5f);
	by = y + h - 66.f;
	Button(m_Ctx, L"닫기", bx, by, bw, bh, m_MenuRow == n, in);
	const std::wstring note = L"월드 목록: Assets/data/worlds.txt";
	m_Ctx.tiny.Draw(note, x + w - 30.f - m_Ctx.tiny.Measure(note), y + h - 24.f, Fade(Color(0.55f, 0.55f, 0.6f), in));
}
