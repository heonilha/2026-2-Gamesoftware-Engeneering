#pragma once

#include <cstdint>
#include <string>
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
	float sway = 0.f;           // wind sway amplitude (px) applied in the sprite shader
};

struct MonsterSpawn
{
	std::string monster;
	float x = 0.f, y = 0.f;
};

// Result of the procedural hunting-field generator.
struct FieldLayout
{
	uint32_t seed = 0;
	Vec2 spawn;                         // player start, center of the camp clearing
	Vec2 gate;                          // exit back to the village
	Vec2 campfire;
	std::vector<Vec2> chests;
	std::vector<int> chestObjects;      // indices into World::Objects()
	std::vector<MonsterSpawn> monsters;
	int bridges = 0;
	int carvedPaths = 0;
	int filledPockets = 0;
};

// A square tile world whose terrain is a painted splat mask (continuous, no visible tiles),
// plus props with colliders stored in a uniform grid. Built either as the hand-placed village
// or as a randomly generated hunting field that is guaranteed to be fully reachable.
class World
{
public:
	static const int MASK_RES = 4;

	void BuildVillage(Renderer* renderer, const Atlas& atlas, const std::vector<Vec2>& reserved);
	void BuildField(Renderer* renderer, const Atlas& atlas, uint32_t seed, int size,
		const std::vector<std::pair<std::string, int>>& population, int chests, FieldLayout& out);
	void Release(Renderer* renderer);

	int Size() const { return m_Size; }
	const Texture& MaskTexture() const { return m_MaskTex; }
	const Texture& MinimapTexture() const { return m_MiniTex; }
	const std::vector<WorldObject>& Objects() const { return m_Objects; }
	const std::vector<std::vector<Vec2>>& Roads() const { return m_Roads; }

	bool Blocked(float x, float y, float radius) const;
	float Mask(int channel, float x, float y) const;
	bool TileOpen(int tx, int ty) const;          // field: walkable and reachable from the spawn
	int PathDistance(int tx, int ty) const;       // field: BFS steps from the spawn, -1 if closed
	void SetObjectSprite(int index, const Sprite* sprite);
	// Independent check that uses only the runtime collision test: walkable tile centers inside
	// the map that a player starting at (sx, sy) cannot walk to. The generator guarantees 0.
	int CountUnreachableWalkable(float sx, float sy, int* walkable = nullptr) const;

private:
	void Reset(int size);
	void Paint(int ch, float cx, float cy, float radius, float soft);
	void PaintRoad(const std::vector<Vec2>& pts, float width);
	void PaintRect(int ch, float x0, float y0, float x1, float y1, float soft);
	bool Free(float x, float y, float margin) const;
	void Occupy(float x0, float y0, float x1, float y1);
	int Add(const Sprite* s, float x, float y);
	void Insert(int index);
	void BuildTextures(Renderer* renderer);
	void UploadMask(Renderer* renderer);
	bool OnBridge(float x, float y) const;
	// BFS over tile centers using only Blocked(); seen[t] = 1 for tiles reachable from the start.
	void CollisionReachable(float startX, float startY, std::vector<unsigned char>& seen) const;

	int m_Size = 128;
	int m_MaskN = 128 * MASK_RES;
	std::vector<float> m_Mask[4];
	std::vector<unsigned char> m_Occupied;
	std::vector<unsigned char> m_BuildingTiles;
	std::vector<unsigned char> m_TreeTiles;
	std::vector<unsigned char> m_Bridge;
	std::vector<unsigned char> m_Open;
	std::vector<int> m_Distance;
	std::vector<std::vector<int>> m_Cells;
	std::vector<WorldObject> m_Objects;
	std::vector<std::vector<Vec2>> m_Roads;
	Texture m_MaskTex;
	Texture m_MiniTex;
};
