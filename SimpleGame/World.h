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

struct WorldDef;

// A house placed in a village: footprint center, the tile in front of its door and the object.
struct HouseSlot
{
	std::string sprite;
	float x = 0.f, y = 0.f;
	Vec2 door;
	int object = -1;
};

struct VillageLayout
{
	Vec2 center;
	float radius = 16.f;
	std::vector<HouseSlot> houses;
	std::vector<Vec2> work;          // theme work spots: field rows, shore, stalls, woodpiles...
	std::vector<Vec2> gather;        // plaza benches and corners where people stop to chat
	std::vector<Vec2> entrances;     // where roads enter the village
	// landmarks of the hub (special NPC posts); zero elsewhere
	Vec2 hall, shop, farm, pavilion;
};

// A road between two villages as a dense walkable polyline (center to center).
struct RoadLayout
{
	int a = -1, b = -1;
	std::vector<Vec2> pts;
};

// Result of the overworld generator: five villages joined by roads, wilderness in between.
struct OverworldLayout
{
	uint32_t seed = 0;
	Vec2 start;                                     // new game start, in front of the hub's hall
	std::vector<VillageLayout> villages;
	std::vector<RoadLayout> roads;
	std::vector<Vec2> chests;
	std::vector<int> chestObjects;                  // indices into World::Objects()
	Vec2 busStop;                                   // the hub's bus stop: the gate to other worlds (WorldGate.h)
	bool hasBusStop = false;
	std::vector<MonsterSpawn> monsters;             // initial population
	std::vector<std::pair<std::string, std::vector<Vec2>>> spawnPools;   // per monster type: respawn spots
	int bridges = 0;
	int carvedPaths = 0;
	int filledPockets = 0;
};

// A square tile world whose terrain is a painted splat mask (continuous, no visible tiles),
// plus props with colliders stored in a uniform grid. Built by the overworld generator
// (WorldGen.cpp): five villages, roads and wilderness, guaranteed to be fully reachable.
class World
{
public:
	static const int MASK_RES = 4;

	static const int CHUNK = 16;

	void BuildOverworld(Renderer* renderer, const Atlas& atlas, const WorldDef& def,
		const std::vector<std::pair<std::string, int>>& population, int chests, OverworldLayout& out);
	void Release(Renderer* renderer);

	int Size() const { return m_Size; }
	const Texture& MaskTexture() const { return m_MaskTex; }
	const Texture& MinimapTexture() const { return m_MiniTex; }
	const std::vector<WorldObject>& Objects() const { return m_Objects; }
	const std::vector<std::vector<Vec2>>& Roads() const { return m_Roads; }

	bool Blocked(float x, float y, float radius) const;
	float Mask(int channel, float x, float y) const;
	bool TileOpen(int tx, int ty) const;          // walkable and reachable from the hub
	bool NavWalkable(int tx, int ty) const;       // collision-verified tile center (r = 0.3)
	bool NavCanStep(int tx, int ty, int dx, int dy) const;
	int PathDistance(int tx, int ty) const;       // BFS steps from the hub, -1 if closed
	// Object indices bucketed in CHUNK x CHUNK tile chunks, for drawing only what is on screen.
	int ChunksPerSide() const { return m_ChunkN; }
	const std::vector<int>& Chunk(int cx, int cy) const { return m_Chunks[(size_t)cy * m_ChunkN + cx]; }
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
	void UploadMask(Renderer* renderer);
	bool OnBridge(float x, float y) const;
	void BuildChunks();
	void BuildNavGrid();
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
	std::vector<unsigned char> m_NavMask;
	std::vector<int> m_Distance;
	std::vector<std::vector<int>> m_Cells;
	std::vector<WorldObject> m_Objects;
	std::vector<std::vector<Vec2>> m_Roads;
	std::vector<std::vector<int>> m_Chunks;
	int m_ChunkN = 0;
	Texture m_MaskTex;
	Texture m_MiniTex;
};
