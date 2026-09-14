#pragma once

#include <string>
#include <unordered_map>

#include "Renderer.h"

struct Sprite
{
	const Texture* tex = nullptr;
	float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
	float w = 0, h = 0;
	float ax = 0, ay = 0;   // anchor pixel: where the sprite touches its world position
	float fw = 0, fd = 0;   // building footprint in tiles (0 for small props)
};

// Texture atlas + the name/rect/anchor table written by Tools/asset_gen/build.py.
class Atlas
{
public:
	bool Load(Renderer* renderer, const std::string& png, const std::string& txt);
	const Sprite* Get(const std::string& name) const;
	const Sprite* Find(const std::string& name) const; // like Get, but silent when missing

	void Draw(Renderer* renderer, const Sprite* s, float x, float y, const Color& c,
		bool flipX = false, float scale = 1.f, const SpriteFx* fx = nullptr) const;

private:
	Texture m_Tex;
	std::unordered_map<std::string, Sprite> m_Sprites;
};
