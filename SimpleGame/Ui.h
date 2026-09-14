#pragma once

#include <string>
#include <vector>

#include "Context.h"

// Shared HUD building blocks so every scene has the same look.
namespace Ui
{
	extern const Color GOLD;
	extern const Color INK;

	float Clamp01(float t);
	float EaseOut(float t);
	float EaseOutBack(float t);
	Color Fade(const Color& c, float a);
	Color Lighten(const Color& c, float t);
	Color Darken(const Color& c, float t);

	// Top y for one line of text vertically centered inside a box.
	float TextTop(const Font& f, float boxY, float boxH);
	bool Hit(float mx, float my, float x, float y, float w, float h);

	PanelStyle DarkPanel();
	float Keycap(GameContext& ctx, const std::wstring& label, float x, float y, float opacity);
	void Bar(Renderer* r, float x, float y, float w, float h, float fill, const Color& top, const Color& bottom,
		float opacity = 1.f, float trail = -1.f);
	void TextOutlined(Font& f, const std::wstring& text, float x, float y, const Color& color, const Color& outline,
		float thickness = 2.f);
	// Rounded button; returns true while hovered. `selected` draws the highlighted style.
	bool Button(GameContext& ctx, const std::wstring& label, float x, float y, float w, float h, bool selected,
		float opacity = 1.f, bool enabled = true);

	class ToastList
	{
	public:
		void Push(const std::wstring& text, const Color& accent, const Sprite* icon = nullptr);
		void Update(float dt);
		void Draw(GameContext& ctx, float right, float top);

	private:
		struct Toast
		{
			std::wstring text;
			Color accent;
			const Sprite* icon = nullptr;
			float t = 0.f;
		};
		std::vector<Toast> m_Toasts;
	};
}
