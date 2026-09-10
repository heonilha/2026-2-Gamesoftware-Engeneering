#pragma once

#include <vector>

#include "Atlas.h"
#include "Renderer.h"

struct Vec2
{
	float x = 0.f;
	float y = 0.f;
};

enum class Shape { None, Circle, Box };

struct WorldObject
{
	const Sprite* sprite = nullptr;
	float x = 0.f, y = 0.f;     // world position of the sprite anchor (ground center)
	bool flat = false;          // ground decal: drawn before all upright sprites
	bool flip = false;
	bool building = false;
	Shape shape = Shape::None;
	float r = 0.f;              // circle collider radius
	float hx = 0.f, hy = 0.f;   // box collider half extents
};

// The village map: a 128x128-tile world whose terrain is a painted splat mask
// (continuous, no tiles), plus buildings/props with colliders in a uniform grid.
class World
{
public:
	static const int SIZE = 128;
	static const int MASK_RES = 4;

	void Build(Renderer* renderer, const Atlas& atlas, const std::vector<Vec2>& reserved);

	const Texture& MaskTexture() const { return m_MaskTex; }
	const Texture& MinimapTexture() const { return m_MiniTex; }
	const std::vector<WorldObject>& Objects() const { return m_Objects; }
	const std::vector<std::vector<Vec2>>& Roads() const { return m_Roads; }

	bool Blocked(float x, float y, float radius) const;
	float Mask(int channel, float x, float y) const;

private:
	void Paint(int ch, float cx, float cy, float radius, float soft);
	void PaintRoad(const std::vector<Vec2>& pts, float width);
	void PaintRect(int ch, float x0, float y0, float x1, float y1, float soft);
	bool Free(float x, float y, float margin) const;
	void Occupy(float x0, float y0, float x1, float y1);
	int Add(const Sprite* s, float x, float y);
	void Insert(int index);
	void BuildTextures(Renderer* renderer);

	std::vector<float> m_Mask[4];
	std::vector<unsigned char> m_Occupied;
	std::vector<unsigned char> m_BuildingTiles;
	std::vector<unsigned char> m_TreeTiles;
	std::vector<std::vector<int>> m_Cells;
	std::vector<WorldObject> m_Objects;
	std::vector<std::vector<Vec2>> m_Roads;
	Texture m_MaskTex;
	Texture m_MiniTex;
};
