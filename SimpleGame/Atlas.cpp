#include "stdafx.h"
#include "Atlas.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

bool Atlas::Load(Renderer* renderer, const std::string& png, const std::string& txt)
{
	m_Tex = renderer->LoadTexture(png, false, false);
	if (m_Tex.id == 0)
		return false;

	std::ifstream file(txt);
	if (!file)
	{
		std::cout << "Atlas table missing: " << txt << "\n";
		return false;
	}
	std::string line;
	while (std::getline(file, line))
	{
		std::istringstream ss(line);
		std::string name;
		float x, y, w, h, ax, ay, fw, fd;
		if (!(ss >> name >> x >> y >> w >> h >> ax >> ay >> fw >> fd))
			continue;
		Sprite s;
		s.tex = &m_Tex;
		s.u0 = x / m_Tex.w;
		s.v0 = y / m_Tex.h;
		s.u1 = (x + w) / m_Tex.w;
		s.v1 = (y + h) / m_Tex.h;
		s.w = w;
		s.h = h;
		s.ax = ax;
		s.ay = ay;
		s.fw = fw;
		s.fd = fd;
		m_Sprites[name] = s;
	}
	return true;
}

const Sprite* Atlas::Get(const std::string& name) const
{
	auto it = m_Sprites.find(name);
	if (it == m_Sprites.end())
	{
		std::cout << "Missing sprite: " << name << "\n";
		return nullptr;
	}
	return &it->second;
}

void Atlas::Draw(Renderer* renderer, const Sprite* s, float x, float y, const Color& c, bool flipX, float scale, const SpriteFx* fx) const
{
	if (!s)
		return;
	const float w = s->w * scale;
	const float h = s->h * scale;
	const float ax = (flipX ? (s->w - s->ax) : s->ax) * scale;
	// Snap to whole pixels so 1:1 sprites stay crisp under linear filtering.
	const float px = std::floor(x - ax + 0.5f);
	const float py = std::floor(y - s->ay * scale + 0.5f);
	if (flipX)
		renderer->DrawSprite(*s->tex, px, py, w, h, s->u1, s->v0, s->u0, s->v1, c, fx);
	else
		renderer->DrawSprite(*s->tex, px, py, w, h, s->u0, s->v0, s->u1, s->v1, c, fx);
}

const Sprite* Atlas::Find(const std::string& name) const
{
	auto it = m_Sprites.find(name);
	return it == m_Sprites.end() ? nullptr : &it->second;
}
