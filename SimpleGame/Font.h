#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "Renderer.h"

struct HDC__;
struct HFONT__;
struct HBITMAP__;

// Runtime glyph atlas: any character (incl. Hangul) is rasterized on first use by drawing it
// with GDI's hinted TextOut into a scratch DIB, then packed into a GL texture.
class Font
{
public:
	~Font();

	bool Create(Renderer* renderer, const wchar_t* face, int pixelHeight, bool bold);

	float Draw(const std::wstring& text, float x, float y, const Color& color, int maxChars = -1);
	void DrawShadowed(const std::wstring& text, float x, float y, const Color& color, const Color& shadow,
		float offset = 2.f, int maxChars = -1);
	float Measure(const std::wstring& text, int maxChars = -1);
	std::vector<std::wstring> Wrap(const std::wstring& text, float maxWidth);

	float LineHeight() const { return m_LineHeight; }
	int PixelHeight() const { return m_PixelHeight; }

private:
	struct Glyph
	{
		float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
		int w = 0, h = 0;
		int ox = 0, oy = 0;
		float advance = 0;
	};

	const Glyph& GetGlyph(wchar_t ch);

	Renderer* m_Renderer = nullptr;
	HDC__* m_DC = nullptr;
	HFONT__* m_Font = nullptr;
	void* m_OldFont = nullptr;
	HBITMAP__* m_Dib = nullptr;
	void* m_OldBitmap = nullptr;
	unsigned char* m_DibBits = nullptr;
	int m_Cell = 0;

	Texture m_Tex;
	int m_AtlasSize = 1024;
	int m_PenX = 1;
	int m_PenY = 1;
	int m_RowH = 0;

	int m_Ascent = 0;
	float m_LineHeight = 0.f;
	int m_PixelHeight = 0;
	std::unordered_map<wchar_t, Glyph> m_Glyphs;
};
