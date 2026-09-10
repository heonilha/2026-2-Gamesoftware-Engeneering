#include "stdafx.h"
#include "Font.h"

#include <algorithm>
#include <cmath>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

Font::~Font()
{
	if (m_DC)
	{
		if (m_OldFont)
			SelectObject(m_DC, (HGDIOBJ)m_OldFont);
		DeleteDC(m_DC);
	}
	if (m_Font)
		DeleteObject(m_Font);
}

bool Font::Create(Renderer* renderer, const wchar_t* face, int pixelHeight, bool bold)
{
	m_Renderer = renderer;
	m_PixelHeight = pixelHeight;
	m_DC = CreateCompatibleDC(nullptr);
	m_Font = CreateFontW(-pixelHeight, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
		DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
	if (!m_DC || !m_Font)
		return false;
	m_OldFont = SelectObject(m_DC, m_Font);

	TEXTMETRICW tm;
	GetTextMetricsW(m_DC, &tm);
	m_Ascent = tm.tmAscent;
	m_LineHeight = std::max((float)tm.tmHeight, std::round(pixelHeight * 1.5f));

	std::vector<unsigned char> empty((size_t)m_AtlasSize * m_AtlasSize * 4, 0);
	m_Tex = renderer->CreateTexture(m_AtlasSize, m_AtlasSize, empty.data(), false, true);
	return m_Tex.id != 0;
}

const Font::Glyph& Font::GetGlyph(wchar_t ch)
{
	auto it = m_Glyphs.find(ch);
	if (it != m_Glyphs.end())
		return it->second;

	Glyph g;
	GLYPHMETRICS gm;
	const MAT2 identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
	DWORD size = GetGlyphOutlineW(m_DC, ch, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &identity);
	if (size != GDI_ERROR)
	{
		g.advance = (float)gm.gmCellIncX;
		const int w = (int)gm.gmBlackBoxX;
		const int h = (int)gm.gmBlackBoxY;
		if (size > 0 && w > 0 && h > 0)
		{
			std::vector<unsigned char> buf(size);
			GetGlyphOutlineW(m_DC, ch, GGO_GRAY8_BITMAP, &gm, size, buf.data(), &identity);
			const int pitch = (w + 3) & ~3;

			if (m_PenX + w + 1 >= m_AtlasSize)
			{
				m_PenX = 1;
				m_PenY += m_RowH + 1;
				m_RowH = 0;
			}
			if (m_PenY + h + 1 < m_AtlasSize)
			{
				// GGO_GRAY8 coverage is 0..64; store as premultiplied white.
				std::vector<unsigned char> rgba((size_t)w * h * 4);
				for (int y = 0; y < h; ++y)
				{
					for (int x = 0; x < w; ++x)
					{
						const int v = std::min(255, buf[(size_t)y * pitch + x] * 255 / 64);
						unsigned char* p = &rgba[((size_t)y * w + x) * 4];
						p[0] = p[1] = p[2] = p[3] = (unsigned char)v;
					}
				}
				m_Renderer->UpdateTexture(m_Tex, m_PenX, m_PenY, w, h, rgba.data());
				const float inv = 1.f / m_AtlasSize;
				g.u0 = m_PenX * inv;
				g.v0 = m_PenY * inv;
				g.u1 = (m_PenX + w) * inv;
				g.v1 = (m_PenY + h) * inv;
				g.w = w;
				g.h = h;
				g.ox = gm.gmptGlyphOrigin.x;
				g.oy = gm.gmptGlyphOrigin.y;
				m_PenX += w + 1;
				m_RowH = std::max(m_RowH, h);
			}
		}
	}
	return m_Glyphs.emplace(ch, g).first->second;
}

float Font::Draw(const std::wstring& text, float x, float y, const Color& color, int maxChars)
{
	const float startX = std::floor(x + 0.5f);
	float pen = startX;
	const float base = std::floor(y + 0.5f) + m_Ascent;
	const int n = maxChars < 0 ? (int)text.size() : std::min(maxChars, (int)text.size());
	for (int i = 0; i < n; ++i)
	{
		const wchar_t ch = text[i];
		if (ch == L'\n')
			continue;
		const Glyph& g = GetGlyph(ch);
		if (g.w > 0)
			m_Renderer->DrawSprite(m_Tex, pen + g.ox, base - g.oy, (float)g.w, (float)g.h, g.u0, g.v0, g.u1, g.v1, color);
		pen += g.advance;
	}
	return pen - startX;
}

void Font::DrawShadowed(const std::wstring& text, float x, float y, const Color& color, const Color& shadow,
	float offset, int maxChars)
{
	Draw(text, x + offset * 0.5f, y + offset, shadow, maxChars);
	Draw(text, x, y, color, maxChars);
}

float Font::Measure(const std::wstring& text, int maxChars)
{
	float w = 0.f;
	const int n = maxChars < 0 ? (int)text.size() : std::min(maxChars, (int)text.size());
	for (int i = 0; i < n; ++i)
	{
		if (text[i] != L'\n')
			w += GetGlyph(text[i]).advance;
	}
	return w;
}

std::vector<std::wstring> Font::Wrap(const std::wstring& text, float maxWidth)
{
	std::vector<std::wstring> lines;
	size_t start = 0;
	while (start <= text.size())
	{
		size_t nl = text.find(L'\n', start);
		if (nl == std::wstring::npos)
			nl = text.size();
		const std::wstring para = text.substr(start, nl - start);

		std::wstring line;
		size_t i = 0;
		while (i <= para.size())
		{
			size_t j = para.find(L' ', i);
			if (j == std::wstring::npos)
				j = para.size();
			const std::wstring word = para.substr(i, j - i);
			const std::wstring candidate = line.empty() ? word : line + L" " + word;
			if (!line.empty() && Measure(candidate) > maxWidth)
			{
				lines.push_back(line);
				line = word;
			}
			else
			{
				line = candidate;
			}
			while (line.size() > 1 && Measure(line) > maxWidth)
			{
				size_t k = line.size();
				while (k > 1 && Measure(line.substr(0, k)) > maxWidth)
					--k;
				lines.push_back(line.substr(0, k));
				line = line.substr(k);
			}
			i = j + 1;
		}
		lines.push_back(line);
		start = nl + 1;
	}
	return lines;
}
