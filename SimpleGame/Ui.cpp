#include "stdafx.h"
#include "Ui.h"

#include <algorithm>
#include <cmath>

namespace Ui
{
	const Color GOLD = Color::Rgb(246, 206, 120);
	const Color INK = Color::Rgb(244, 240, 230);

	float Clamp01(float t) { return t < 0.f ? 0.f : (t > 1.f ? 1.f : t); }
	float EaseOut(float t) { t = Clamp01(t); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }
	float EaseOutBack(float t)
	{
		t = Clamp01(t);
		const float c1 = 1.70158f, c3 = c1 + 1.f;
		return 1.f + c3 * (t - 1.f) * (t - 1.f) * (t - 1.f) + c1 * (t - 1.f) * (t - 1.f);
	}
	Color Fade(const Color& c, float a) { return Color(c.r, c.g, c.b, c.a * a); }
	Color Lighten(const Color& c, float t) { return Color(c.r + (1 - c.r) * t, c.g + (1 - c.g) * t, c.b + (1 - c.b) * t, c.a); }
	Color Darken(const Color& c, float t) { return Color(c.r * (1 - t), c.g * (1 - t), c.b * (1 - t), c.a); }

	float TextTop(const Font& f, float boxY, float boxH)
	{
		return boxY + (boxH - f.PixelHeight() * 1.34f) * 0.5f;
	}

	bool Hit(float mx, float my, float x, float y, float w, float h)
	{
		return mx >= x && my >= y && mx < x + w && my < y + h;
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

	float Keycap(GameContext& ctx, const std::wstring& label, float x, float y, float opacity)
	{
		const float w = std::max(26.f, ctx.smallBold.Measure(label) + 18.f), h = 26.f;
		PanelStyle k;
		k.radius = 6.f;
		k.fillTop = Color(0.99f, 0.98f, 0.94f, 0.97f);
		k.fillBottom = Color(0.84f, 0.82f, 0.78f, 0.97f);
		k.border = Color(0.22f, 0.18f, 0.26f, 0.9f);
		k.borderWidth = 1.5f;
		k.shadow = Color(0.f, 0.f, 0.f, 0.4f);
		k.shadowSize = 1.5f;
		k.shadowOffsetY = 2.f;
		ctx.r->DrawPanel(x, y, w, h, k, opacity);
		const float tw = ctx.smallBold.Measure(label);
		ctx.smallBold.Draw(label, x + (w - tw) * 0.5f, TextTop(ctx.smallBold, y, h), Color(0.18f, 0.15f, 0.22f, opacity));
		return w;
	}

	void Bar(Renderer* r, float x, float y, float w, float h, float fill, const Color& top, const Color& bottom,
		float opacity, float trail)
	{
		PanelStyle bg;
		bg.radius = h * 0.5f;
		bg.fillTop = Color(0.03f, 0.03f, 0.06f, 0.75f);
		bg.fillBottom = Color(0.08f, 0.08f, 0.12f, 0.8f);
		bg.border = Color(1.f, 1.f, 1.f, 0.14f);
		bg.borderWidth = 1.f;
		bg.shadow.a = 0.f;
		r->DrawPanel(x, y, w, h, bg, opacity);
		const float inset = 2.f;
		if (trail > fill)
		{
			PanelStyle t;
			t.radius = (h - inset * 2) * 0.5f;
			t.fillTop = t.fillBottom = Color(1.f, 0.95f, 0.85f, 0.75f);
			t.shadow.a = 0.f;
			r->DrawPanel(x + inset, y + inset, std::max(h - inset * 2, (w - inset * 2) * Clamp01(trail)), h - inset * 2, t, opacity);
		}
		if (fill <= 0.f)
			return;
		PanelStyle f;
		f.radius = (h - inset * 2) * 0.5f;
		f.fillTop = top;
		f.fillBottom = bottom;
		f.shadow.a = 0.f;
		f.highlight = 0.18f;
		r->DrawPanel(x + inset, y + inset, std::max(h - inset * 2, (w - inset * 2) * Clamp01(fill)), h - inset * 2, f, opacity);
	}

	void TextOutlined(Font& f, const std::wstring& text, float x, float y, const Color& color, const Color& outline, float t)
	{
		const float offs[8][2] = { { -t, 0 }, { t, 0 }, { 0, -t }, { 0, t }, { -t, -t }, { t, -t }, { -t, t }, { t, t } };
		for (const auto& o : offs)
			f.Draw(text, x + o[0], y + o[1], outline);
		f.Draw(text, x, y, color);
	}

	bool Button(GameContext& ctx, const std::wstring& label, float x, float y, float w, float h, bool selected,
		float opacity, bool enabled)
	{
		const bool hover = enabled && ctx.input.MouseInside() && Hit(ctx.input.MouseX(), ctx.input.MouseY(), x, y, w, h);
		const bool on = enabled && (selected || hover);
		PanelStyle st;
		st.radius = std::min(14.f, h * 0.5f);
		if (on)
		{
			st.fillTop = Color::Rgb(255, 238, 190, 0.98f);
			st.fillBottom = Color::Rgb(240, 196, 110, 0.98f);
			st.border = Color::Rgb(150, 96, 38);
			st.highlight = 0.25f;
		}
		else
		{
			st.fillTop = Color(0.16f, 0.16f, 0.24f, 0.92f);
			st.fillBottom = Color(0.09f, 0.09f, 0.14f, 0.94f);
			st.border = Color(1.f, 1.f, 1.f, enabled ? 0.2f : 0.08f);
		}
		st.borderWidth = 1.5f;
		st.shadow = Color(0.f, 0.f, 0.f, 0.35f);
		st.shadowSize = 6.f;
		st.shadowOffsetY = 3.f;
		ctx.r->DrawPanel(x, y, w, h, st, opacity);
		Font& f = ctx.textBold;
		const float tw = f.Measure(label);
		const Color tc = on ? Color::Rgb(62, 38, 20) : (enabled ? INK : Color(0.5f, 0.5f, 0.55f));
		f.Draw(label, x + (w - tw) * 0.5f, TextTop(f, y, h), Fade(tc, opacity));
		return hover;
	}

	void ToastList::Push(const std::wstring& text, const Color& accent, const Sprite* icon)
	{
		Toast t;
		t.text = text;
		t.accent = accent;
		t.icon = icon;
		m_Toasts.push_back(t);
		if (m_Toasts.size() > 5)
			m_Toasts.erase(m_Toasts.begin());
	}

	void ToastList::Update(float dt)
	{
		for (Toast& t : m_Toasts)
			t.t += dt;
		m_Toasts.erase(std::remove_if(m_Toasts.begin(), m_Toasts.end(), [](const Toast& t) { return t.t > 3.8f; }), m_Toasts.end());
	}

	void ToastList::Draw(GameContext& ctx, float right, float top)
	{
		float y = top;
		for (const Toast& t : m_Toasts)
		{
			const float in = EaseOut(t.t / 0.3f);
			const float a = in * Clamp01((3.8f - t.t) / 0.5f);
			const float iconW = t.icon ? 30.f : 0.f;
			const float w = ctx.small.Measure(t.text) + 40.f + iconW;
			const float x = right - w + (1.f - in) * 40.f;
			PanelStyle st = DarkPanel();
			st.radius = 10.f;
			st.border = Fade(t.accent, 0.6f);
			ctx.r->DrawPanel(x, y, w, 38.f, st, a);
			ctx.r->DrawRect(x + 8.f, y + 9.f, 3.f, 20.f, Fade(t.accent, a));
			float tx = x + 20.f;
			if (t.icon)
			{
				const float s = std::min(1.f, 26.f / std::max(t.icon->w, t.icon->h));
				ctx.atlas.Draw(ctx.r, t.icon, tx + 12.f, y + 19.f + (t.icon->h * 0.5f - t.icon->ay) * s, Color(1.f, 1.f, 1.f, a), false, s);
				tx += iconW;
			}
			ctx.small.Draw(t.text, tx, TextTop(ctx.small, y, 38.f), Fade(INK, a));
			y += 46.f;
		}
	}
}
