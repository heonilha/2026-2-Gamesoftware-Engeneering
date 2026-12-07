#include "stdafx.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <queue>
#include <random>

#include "WorldData.h"

// Procedural overworld: five villages joined by roads, wilderness in between.
//
//  1. Terrain mask from value-noise fBm sampled on a half-tile grid: lakes, forest floor, bare dirt.
//     Villages flatten the noise around them; the lake village and the hub's pond are painted in.
//  2. Roads: cheapest path between village centers over a terrain cost (water and other villages
//     are expensive), smoothed and painted; road tiles over water become bridges.
//  3. Villages: cobbled plaza with a well, benches and lamps, landmark buildings (hub), houses
//     spread around the plaza, theme decoration and work spots (fields, shore, stalls, woodpiles).
//  4. Wilderness blockers (trees/rocks/bushes) from forest density, never on roads or in villages.
//  5. Reachability pass (same guarantee as the old hunting field): pockets are filled, larger cut-off
//     areas are joined to the hub along carved two-tile paths, then a final runtime-collision walk
//     seals anything the tile grid missed.
//  6. Chests, monster spawn pools banded by distance from the hub, decoration, minimap, draw chunks.

namespace
{
	const int POCKET_TILES = 10;
	const float PI = 3.14159265f;

	enum Block : unsigned char { B_NONE, B_TREE, B_ROCK, B_BUSH, B_STUMP, B_LOG, B_RESERVED };

	uint32_t Hash2(int x, int y, uint32_t seed)
	{
		uint32_t h = seed ^ 0x9E3779B9u;
		h ^= (uint32_t)x * 0x85EBCA6Bu;
		h = ((h << 13) | (h >> 19)) * 5u + 0xE6546B64u;
		h ^= (uint32_t)y * 0xC2B2AE35u;
		h = ((h << 13) | (h >> 19)) * 5u + 0xE6546B64u;
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return h;
	}

	float Rand2(int x, int y, uint32_t seed)
	{
		return (Hash2(x, y, seed) & 0xFFFFFF) / 16777215.f;
	}

	float ValueNoise(float x, float y, uint32_t seed)
	{
		const int ix = (int)std::floor(x), iy = (int)std::floor(y);
		float fx = x - ix, fy = y - iy;
		fx = fx * fx * (3.f - 2.f * fx);
		fy = fy * fy * (3.f - 2.f * fy);
		const float a = Rand2(ix, iy, seed), b = Rand2(ix + 1, iy, seed);
		const float c = Rand2(ix, iy + 1, seed), d = Rand2(ix + 1, iy + 1, seed);
		return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
	}

	float Fbm(float x, float y, int octaves, uint32_t seed)
	{
		float sum = 0.f, amp = 0.5f, norm = 0.f;
		for (int o = 0; o < octaves; ++o)
		{
			sum += ValueNoise(x, y, seed + o * 1013u) * amp;
			norm += amp;
			x = x * 2.03f + 17.1f;
			y = y * 2.03f + 9.7f;
			amp *= 0.5f;
		}
		return sum / norm;
	}

	float Smooth(float e0, float e1, float x)
	{
		float t = (x - e0) / (e1 - e0);
		t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
		return t * t * (3.f - 2.f * t);
	}

	// fBm evaluated once per half tile and sampled bilinearly: the terrain frequencies are low,
	// so this looks the same as per-texel noise at a fraction of the cost.
	struct NoiseGrid
	{
		int n = 0;
		std::vector<float> v;

		void Build(int size, float freq, int octaves, uint32_t seed)
		{
			n = size * 2 + 2;
			v.resize((size_t)n * n);
			for (int y = 0; y < n; ++y)
				for (int x = 0; x < n; ++x)
					v[(size_t)y * n + x] = Fbm(x * 0.5f * freq, y * 0.5f * freq, octaves, seed);
		}

		float At(float wx, float wy) const
		{
			const float gx = std::min((float)n - 1.001f, std::max(0.f, wx * 2.f));
			const float gy = std::min((float)n - 1.001f, std::max(0.f, wy * 2.f));
			const int ix = (int)gx, iy = (int)gy;
			const float fx = gx - ix, fy = gy - iy;
			const float a = v[(size_t)iy * n + ix], b = v[(size_t)iy * n + ix + 1];
			const float c = v[(size_t)(iy + 1) * n + ix], d = v[(size_t)(iy + 1) * n + ix + 1];
			return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
		}
	};

	float Dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

	// Chaikin corner cutting, then resampled about one point per tile.
	std::vector<Vec2> SmoothPath(const std::vector<Vec2>& in)
	{
		std::vector<Vec2> pts = in;
		for (int it = 0; it < 3 && pts.size() > 2; ++it)
		{
			std::vector<Vec2> out;
			out.push_back(pts.front());
			for (size_t i = 0; i + 1 < pts.size(); ++i)
			{
				const Vec2 a = pts[i], b = pts[i + 1];
				out.push_back({ a.x * 0.75f + b.x * 0.25f, a.y * 0.75f + b.y * 0.25f });
				out.push_back({ a.x * 0.25f + b.x * 0.75f, a.y * 0.25f + b.y * 0.75f });
			}
			out.push_back(pts.back());
			pts.swap(out);
		}
		std::vector<Vec2> res;
		res.push_back(pts.front());
		float carry = 0.f;
		for (size_t i = 0; i + 1 < pts.size(); ++i)
		{
			const float len = Dist(pts[i], pts[i + 1]);
			float t = 1.f - carry;
			while (t <= len)
			{
				res.push_back({ pts[i].x + (pts[i + 1].x - pts[i].x) * t / len, pts[i].y + (pts[i + 1].y - pts[i].y) * t / len });
				t += 1.f;
			}
			carry = len - (t - 1.f);
		}
		if (Dist(res.back(), pts.back()) > 0.3f)
			res.push_back(pts.back());
		return res;
	}
}

void World::BuildOverworld(Renderer* renderer, const Atlas& atlas, const WorldDef& def,
	const std::vector<std::pair<std::string, int>>& population, int chestCount, OverworldLayout& out)
{
	Reset(def.size);
	const int S = def.size;
	const int NM = m_MaskN;
	const uint32_t seed = def.seed;
	out = OverworldLayout();
	out.seed = seed;

	std::mt19937 rng(seed);
	std::uniform_real_distribution<float> uni(0.f, 1.f);
	auto rnd = [&]() { return uni(rng); };
	auto T = [S](int x, int y) { return y * S + x; };
	const int V = (int)def.villages.size();
	out.villages.resize(V);
	for (int v = 0; v < V; ++v)
	{
		out.villages[v].center = { def.villages[v].cx, def.villages[v].cy };
		out.villages[v].radius = def.villages[v].radius;
	}
	const Vec2 hub = V > 0 ? out.villages[0].center : Vec2{ S * 0.5f, S * 0.5f };

	// signed distance to the nearest village boundary (< 0 inside a village)
	auto villageEdge = [&](float x, float y, int* which) {
		float best = 1e9f;
		for (int v = 0; v < V; ++v)
		{
			const float d = std::hypot(x - out.villages[v].center.x, y - out.villages[v].center.y) - out.villages[v].radius;
			if (d < best)
			{
				best = d;
				if (which)
					*which = v;
			}
		}
		return best;
	};
	auto themeOf = [&](int v) { return def.villages[v].theme; };

	const uint32_t sWater = seed * 7u + 11u, sForest = seed * 13u + 5u, sDirt = seed * 17u + 3u;
	NoiseGrid water, forest, dirt;
	water.Build(S, 0.032f, 4, sWater);
	forest.Build(S, 0.055f, 4, sForest);
	dirt.Build(S, 0.10f, 3, sDirt);

	// the forest village sits in dense pines; the hub keeps its meadows
	auto forestAt = [&](float x, float y) {
		float f = forest.At(x, y);
		for (int v = 0; v < V; ++v)
		{
			if (themeOf(v) != "forest")
				continue;
			const float d = std::hypot(x - out.villages[v].center.x, y - out.villages[v].center.y) - out.villages[v].radius;
			f += 0.2f * (1.f - Smooth(2.f, 34.f, d));
		}
		return f;
	};

	// ---- 1. terrain mask ---------------------------------------------------
	for (int my = 0; my < NM; ++my)
	{
		for (int mx = 0; mx < NM; ++mx)
		{
			const float wx = (mx + 0.5f) / MASK_RES, wy = (my + 0.5f) / MASK_RES;
			const size_t i = (size_t)my * NM + mx;
			const float ve = villageEdge(wx, wy, nullptr);
			const float edge = std::min(std::min(wx, wy), std::min(S - wx, S - wy));
			float w = water.At(wx, wy);
			w -= (1.f - Smooth(3.f, 16.f, ve)) * 0.45f;
			w -= (1.f - Smooth(5.f, 14.f, edge)) * 0.35f;
			m_Mask[3][i] = Smooth(0.62f, 0.69f, w);
			m_Mask[2][i] = Smooth(0.50f, 0.60f, forestAt(wx, wy)) * Smooth(1.f, 7.f, ve);
			m_Mask[0][i] = Smooth(0.68f, 0.75f, dirt.At(wx, wy)) * 0.85f * Smooth(0.f, 6.f, ve);
		}
	}
	// theme water: the fishing village's lake and the hub's pond by the pavilion
	for (int v = 0; v < V; ++v)
	{
		const Vec2 c = out.villages[v].center;
		const float r = out.villages[v].radius;
		if (themeOf(v) == "lake")
		{
			// away from the hub, toward the map corner
			const float dx = c.x - hub.x, dy = c.y - hub.y, dl = std::max(1.f, std::hypot(dx, dy));
			const Vec2 lc = { c.x + dx / dl * (r + 10.f), c.y + dy / dl * (r + 10.f) };
			Paint(3, lc.x, lc.y, 11.f, 3.5f);
			Paint(3, lc.x + dy / dl * 8.f, lc.y - dx / dl * 8.f, 7.f, 3.f);
			Paint(3, lc.x - dy / dl * 9.f + dx / dl * 4.f, lc.y + dx / dl * 9.f + dy / dl * 4.f, 6.f, 3.f);
		}
		if (themeOf(v) == "farm")
		{
			out.villages[v].pavilion = { c.x - 11.f, c.y + 1.5f };
			Paint(3, c.x - 14.5f, c.y + 6.f, 3.6f, 2.4f);
			Paint(3, c.x - 17.f, c.y + 3.5f, 2.6f, 2.f);
		}
	}

	// ---- 2. tile grid and roads ---------------------------------------------
	std::vector<unsigned char> waterT((size_t)S * S, 0), block((size_t)S * S, B_NONE), road((size_t)S * S, 0);
	auto isEdge = [S](int x, int y) { return x < 3 || y < 3 || x >= S - 3 || y >= S - 3; };
	auto maxWater = [&](int tx, int ty) {
		float m = 0.f;
		for (int oy = 0; oy < MASK_RES; ++oy)
			for (int ox = 0; ox < MASK_RES; ++ox)
				m = std::max(m, m_Mask[3][(size_t)(ty * MASK_RES + oy) * NM + tx * MASK_RES + ox]);
		return m;
	};
	for (int ty = 0; ty < S; ++ty)
		for (int tx = 0; tx < S; ++tx)
			waterT[T(tx, ty)] = maxWater(tx, ty) >= 0.45f ? 1 : 0;

	// Cheapest path from any source tile to a tile accepted by isTarget; returns target..source-adjacent.
	auto cheapestPath = [&](const std::vector<int>& sources, const std::function<bool(int)>& isTarget,
		const std::function<int(int)>& enterCost) {
		const int INF = 1 << 29;
		std::vector<int> dist((size_t)S * S, INF), prev((size_t)S * S, -1);
		using Node = std::pair<int, int>;
		std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
		for (int s : sources)
		{
			dist[s] = 0;
			pq.push({ 0, s });
		}
		int target = -1;
		while (!pq.empty())
		{
			const Node n = pq.top();
			pq.pop();
			if (n.first > dist[n.second])
				continue;
			if (isTarget(n.second))
			{
				target = n.second;
				break;
			}
			const int x = n.second % S, y = n.second / S;
			const int nb[4][2] = { { x + 1, y }, { x - 1, y }, { x, y + 1 }, { x, y - 1 } };
			for (const auto& q : nb)
			{
				if (q[0] < 0 || q[1] < 0 || q[0] >= S || q[1] >= S || isEdge(q[0], q[1]))
					continue;
				const int nt = T(q[0], q[1]);
				const int c = enterCost(nt);
				if (c >= INF)
					continue;
				const int nd = n.first + c;
				if (nd < dist[nt])
				{
					dist[nt] = nd;
					prev[nt] = n.second;
					pq.push({ nd, nt });
				}
			}
		}
		std::vector<int> path;
		for (int t = target; t >= 0 && dist[t] > 0; t = prev[t])
			path.push_back(t);
		return path;
	};

	for (const auto& rp : def.roads)
	{
		const Vec2 a = out.villages[rp.first].center, b = out.villages[rp.second].center;
		const int goal = T((int)b.x, (int)b.y);
		const std::vector<int> path = cheapestPath({ T((int)a.x, (int)a.y) }, [&](int t) { return t == goal; },
			[&](int t) {
				const int x = t % S, y = t / S;
				const float cx = x + 0.5f, cy = y + 0.5f;
				int vi = -1;
				const float ve = villageEdge(cx, cy, &vi);
				int c = 4 + (int)(Rand2(x / 3, y / 3, seed ^ 0x51u) * 5.f);   // coarse jitter makes the road wander
				if (waterT[t])
					c += 40;
				if (forestAt(cx, cy) > 0.56f)
					c += 3;
				if (ve < 2.f && vi != rp.first && vi != rp.second)
					c += 60;                                                   // go around other villages
				if (road[t])
					c = 2;                                                     // happily share an existing road
				return c;
			});
		if (path.empty())
			continue;
		std::vector<Vec2> raw;
		raw.push_back(b);
		for (size_t i = 0; i < path.size(); i += 3)
			raw.push_back({ path[i] % S + 0.5f, path[i] / S + 0.5f });
		raw.push_back(a);
		std::reverse(raw.begin(), raw.end());
		RoadLayout rl;
		rl.a = rp.first;
		rl.b = rp.second;
		rl.pts = SmoothPath(raw);
		const bool fromHub = rp.first == 0 || rp.second == 0;
		PaintRoad(rl.pts, fromHub ? 2.6f : 2.2f);
		for (size_t i = 0; i < rl.pts.size(); ++i)
		{
			const Vec2 p = rl.pts[i];
			const Vec2 q = rl.pts[std::min(i + 1, rl.pts.size() - 1)];
			const bool alongX = std::fabs(q.x - p.x) >= std::fabs(q.y - p.y);
			for (int oy = -1; oy <= 1; ++oy)
				for (int ox = -1; ox <= 1; ++ox)
				{
					const int tx = (int)std::floor(p.x + ox * 0.7f), ty = (int)std::floor(p.y + oy * 0.7f);
					if (tx < 0 || ty < 0 || tx >= S || ty >= S)
						continue;
					const int t = T(tx, ty);
					road[t] = 1;
					if (waterT[t] && !m_Bridge[t])
					{
						m_Bridge[t] = alongX ? 1 : 2;
						++out.bridges;
					}
				}
		}
		m_Roads.push_back(rl.pts);
		out.roads.push_back(rl);
	}
	// road entrances: where each road crosses a village boundary
	for (const RoadLayout& rl : out.roads)
	{
		for (int end = 0; end < 2; ++end)
		{
			const int v = end == 0 ? rl.a : rl.b;
			const Vec2 c = out.villages[v].center;
			const float r = out.villages[v].radius;
			for (size_t k = 0; k < rl.pts.size(); ++k)
			{
				const Vec2 p = rl.pts[end == 0 ? k : rl.pts.size() - 1 - k];
				if (Dist(p, c) >= r - 1.f)
				{
					out.villages[v].entrances.push_back(p);
					break;
				}
			}
		}
	}
	// a little margin of road tiles so nothing grows right up to the edge of the road
	std::vector<unsigned char> nearRoad((size_t)S * S, 0);
	for (int ty = 0; ty < S; ++ty)
		for (int tx = 0; tx < S; ++tx)
			if (road[T(tx, ty)])
				for (int oy = -2; oy <= 2; ++oy)
					for (int ox = -2; ox <= 2; ++ox)
					{
						const int nx = tx + ox, ny = ty + oy;
						if (nx >= 0 && ny >= 0 && nx < S && ny < S)
							nearRoad[T(nx, ny)] = 1;
					}

	// ---- 3. villages ----------------------------------------------------------
	auto addObject = [&](const char* name, float x, float y, Shape shape, float a, float b) -> int {
		const Sprite* s = atlas.Find(name);
		if (!s)
			return -1;
		const int idx = Add(s, x, y);
		WorldObject& o = m_Objects[idx];
		o.shape = shape;
		if (shape == Shape::Circle)
			o.r = a;
		else if (shape == Shape::Box)
		{
			o.hx = a;
			o.hy = b;
		}
		if (shape != Shape::None)
			Insert(idx);
		return idx;
	};
	auto reserve = [&](float x0, float y0, float x1, float y1) {
		for (int ty = (int)std::floor(y0); ty <= (int)std::floor(y1); ++ty)
			for (int tx = (int)std::floor(x0); tx <= (int)std::floor(x1); ++tx)
				if (tx >= 0 && ty >= 0 && tx < S && ty < S)
					block[T(tx, ty)] = B_RESERVED;
	};
	auto prop = [&](const char* name, float x, float y, Shape shape, float a, float b, bool flat) -> int {
		const int idx = addObject(name, x, y, shape, a, b);
		if (idx >= 0)
			m_Objects[idx].flat = flat;
		Occupy(x - 0.6f, y - 0.6f, x + 0.6f, y + 0.6f);
		return idx;
	};
	// a footprint is buildable when it is dry, off the roads and not already taken
	auto areaFree = [&](float x0, float y0, float x1, float y1) {
		for (int ty = (int)std::floor(y0); ty <= (int)std::floor(y1); ++ty)
			for (int tx = (int)std::floor(x0); tx <= (int)std::floor(x1); ++tx)
			{
				if (tx < 3 || ty < 3 || tx >= S - 3 || ty >= S - 3)
					return false;
				const int t = T(tx, ty);
				if (waterT[t] || road[t] || block[t] != B_NONE || m_Occupied[t] || maxWater(tx, ty) > 0.15f)
					return false;
			}
		return true;
	};
	auto placeBuilding = [&](VillageLayout& vl, const std::string& sprite, float x, float y) -> bool {
		const Sprite* s = atlas.Find(sprite);
		if (!s)
			return false;
		const float hw = std::max(1.f, s->fw) * 0.5f, hd = std::max(1.f, s->fd) * 0.5f;
		// footprint + a one-tile yard, plus the doorstep in front (+y)
		if (!areaFree(x - hw - 1.f, y - hd - 1.f, x + hw + 1.f, y + hd + 2.f))
			return false;
		const int idx = addObject(sprite.c_str(), x, y, Shape::Box, hw, hd);
		if (idx < 0)
			return false;
		m_Objects[idx].building = true;
		for (int ty = (int)std::floor(y - hd); ty < (int)std::ceil(y + hd); ++ty)
			for (int tx = (int)std::floor(x - hw); tx < (int)std::ceil(x + hw); ++tx)
				m_BuildingTiles[(size_t)ty * m_Size + tx] = 1;
		reserve(x - hw, y - hd, x + hw - 0.01f, y + hd - 0.01f);
		Occupy(x - hw - 1.f, y - hd - 1.f, x + hw + 1.f, y + hd + 2.f);
		HouseSlot h;
		h.sprite = sprite;
		h.x = x;
		h.y = y;
		h.door = { x, y + hd + 0.8f };
		h.object = idx;
		vl.houses.push_back(h);
		// a short dirt path from the doorstep toward the plaza
		const Vec2 c = vl.center;
		const float dl = std::max(0.01f, Dist(h.door, c));
		for (float t = 0.f; t < std::min(dl - 4.f, 7.f); t += 0.5f)
			Paint(0, h.door.x + (c.x - h.door.x) / dl * t, h.door.y + (c.y - h.door.y) / dl * t, 0.55f, 0.35f);
		return true;
	};

	for (int v = 0; v < V; ++v)
	{
		VillageLayout& vl = out.villages[v];
		const VillageDef& vd = def.villages[v];
		const Vec2 c = vl.center;
		const std::string theme = vd.theme;

		// plaza
		Paint(1, c.x, c.y, 4.8f, 0.45f);
		prop("well", c.x, c.y, Shape::Circle, 0.85f, 0.f, false);
		reserve(c.x - 0.9f, c.y - 0.9f, c.x + 0.9f, c.y + 0.9f);
		for (int k = 0; k < 4; ++k)
		{
			const float a = PI * 0.25f + k * PI * 0.5f;
			const float bx = c.x + std::cos(a) * 3.4f, by = c.y + std::sin(a) * 3.4f;
			if (Mask(0, bx, by) < 0.3f)
				prop("bench", bx, by, Shape::Box, 0.7f, 0.25f, false);
			vl.gather.push_back({ c.x + std::cos(a) * 2.4f, c.y + std::sin(a) * 2.4f });
			const float la = a + PI * 0.25f;
			const float lx = c.x + std::cos(la) * 5.6f, ly = c.y + std::sin(la) * 5.6f;
			if (Mask(0, lx, ly) < 0.35f)
				prop("lamp", lx, ly, Shape::Circle, 0.18f, 0.f, false);
		}
		for (const Vec2& e : vl.entrances)
		{
			const float dx = e.x - c.x, dy = e.y - c.y, dl = std::max(0.01f, std::hypot(dx, dy));
			const float sx = e.x - dy / dl * 2.0f, sy = e.y + dx / dl * 2.0f;
			if (!road[T((int)sx, (int)sy)])
				prop("sign_village", sx, sy, Shape::Circle, 0.18f, 0.f, false);
			vl.gather.push_back({ e.x - dx / dl * 2.f, e.y - dy / dl * 2.f });
		}

		// hub landmarks: hall, shop, barn with fields, pavilion by the pond
		if (theme == "farm")
		{
			if (placeBuilding(vl, "village_hall", c.x, c.y - 10.f) || placeBuilding(vl, "village_hall", c.x + 1.5f, c.y - 11.5f))
				vl.hall = vl.houses.back().door;
			if (placeBuilding(vl, "shop", c.x + 10.f, c.y - 1.5f) || placeBuilding(vl, "shop", c.x + 11.5f, c.y - 2.5f))
				vl.shop = vl.houses.back().door;
			if (placeBuilding(vl, "barn", c.x - 1.f, c.y + 9.5f) || placeBuilding(vl, "barn", c.x + 1.f, c.y + 11.f))
			{
				const HouseSlot& barn = vl.houses.back();
				vl.farm = { barn.x + 4.6f, barn.y + 3.4f };
				// two fenced fields beside the barn
				const float fx0 = barn.x + 3.4f, fy0 = barn.y - 1.f;
				for (int f = 0; f < 2; ++f)
				{
					const float x0 = fx0 + f * 6.2f, y0 = fy0, x1 = x0 + 5.f, y1 = y0 + 7.f;
					if (!areaFree(x0, y0, x1, y1))
						continue;
					PaintRect(0, x0, y0, x1, y1, 0.25f);
					for (float y = y0 + 0.8f; y < y1 - 0.4f; y += 1.0f)
						for (float x = x0 + 0.6f; x < x1 - 0.4f; x += 0.85f)
						{
							const int ci = addObject("cabbage", x + (rnd() - 0.5f) * 0.12f, y, Shape::None, 0.f, 0.f);
							if (ci >= 0)
								m_Objects[ci].flat = true;
						}
					for (float x = x0; x < x1 - 0.01f; x += 1.f)
					{
						addObject("fence_x", x + 0.5f, y0 - 0.1f, Shape::Box, 0.5f, 0.1f);
						if (x + 0.5f < x0 + 2.f || x + 0.5f > x0 + 3.f)
							addObject("fence_x", x + 0.5f, y1 + 0.1f, Shape::Box, 0.5f, 0.1f);
					}
					Occupy(x0 - 0.5f, y0 - 0.5f, x1 + 0.5f, y1 + 0.5f);
					for (int k = 0; k < 3; ++k)
						vl.work.push_back({ x0 + 1.f + k * 1.5f, y1 + 0.9f });
				}
				prop("haystack", barn.x - 3.4f, barn.y + 1.5f, Shape::Circle, 0.6f, 0.f, false);
				prop("scarecrow", fx0 + 2.5f, fy0 + 3.5f, Shape::Circle, 0.25f, 0.f, false);
			}
			const Vec2 pv = vl.pavilion;
			if (areaFree(pv.x - 1.5f, pv.y - 1.5f, pv.x + 1.5f, pv.y + 1.5f))
			{
				prop("pavilion", pv.x, pv.y, Shape::Box, 1.3f, 1.3f, false);
				reserve(pv.x - 1.3f, pv.y - 1.3f, pv.x + 1.29f, pv.y + 1.29f);
			}
			vl.pavilion = { pv.x + 1.f, pv.y + 2.1f };
			const Vec2 tb[] = { { pv.x - 1.6f, pv.y - 2.f }, { pv.x + 2.4f, pv.y - 1.2f } };
			for (const Vec2& p : tb)
				if (Free(p.x, p.y, 0.4f))
				{
					const int ti = addObject("tree_blossom", p.x, p.y, Shape::Circle, 0.38f, 0.f);
					if (ti >= 0)
						m_Objects[ti].sway = 1.f;
					Occupy(p.x - 0.6f, p.y - 0.6f, p.x + 0.6f, p.y + 0.6f);
				}
		}

		// houses: farthest-point sampling over valid spots in a ring around the plaza
		std::vector<Vec2> cands;
		for (int k = 0; k < 900; ++k)
		{
			const float a = rnd() * 2.f * PI, r = 7.5f + rnd() * (vd.radius - 9.f);
			cands.push_back({ c.x + std::cos(a) * r, c.y + std::sin(a) * r });
		}
		std::vector<Vec2> placed;
		for (const HouseSlot& h : vl.houses)
			placed.push_back({ h.x, h.y });
		for (const std::string& sprite : vd.houses)
		{
			float bestScore = -1.f;
			int best = -1;
			for (size_t k = 0; k < cands.size(); ++k)
			{
				const Sprite* s = atlas.Find(sprite);
				if (!s)
					break;
				const float hw = s->fw * 0.5f, hd = s->fd * 0.5f;
				const Vec2 p = cands[k];
				if (!areaFree(p.x - hw - 1.f, p.y - hd - 1.f, p.x + hw + 1.f, p.y + hd + 2.f))
					continue;
				float score = 1e9f;
				for (const Vec2& q : placed)
					score = std::min(score, Dist(p, q));
				score = std::min(score, 30.f) - Dist(p, c) * 0.15f;   // spread out, but stay near the plaza
				if (score > bestScore)
				{
					bestScore = score;
					best = (int)k;
				}
			}
			if (best >= 0 && placeBuilding(vl, sprite, cands[best].x, cands[best].y))
				placed.push_back(cands[best]);
		}

		// theme decoration and work spots
		auto ring = [&](int count, float r0, float r1, const std::function<void(float, float)>& fn) {
			for (int k = 0, tries = 0; k < count && tries < count * 30; ++tries)
			{
				const float a = rnd() * 2.f * PI, r = r0 + rnd() * (r1 - r0);
				const float x = c.x + std::cos(a) * r, y = c.y + std::sin(a) * r;
				if (!Free(x, y, 0.5f) || road[T((int)x, (int)y)] || block[T((int)x, (int)y)] != B_NONE)
					continue;
				fn(x, y);
				++k;
			}
		};
		if (theme == "forest")
		{
			ring(6, 6.f, vd.radius - 1.f, [&](float x, float y) {
				prop("log", x, y, Shape::Box, 0.45f, 0.22f, false);
				prop("stump", x + 1.1f, y + 0.4f, Shape::Circle, 0.3f, 0.f, false);
				vl.work.push_back({ x + 0.2f, y + 1.1f });
			});
		}
		else if (theme == "lake")
		{
			// working spots along the shore, a few barrels and reeds
			for (int k = 0; k < 400 && vl.work.size() < 6; ++k)
			{
				const float a = rnd() * 2.f * PI, r = 8.f + rnd() * (vd.radius + 10.f);
				const float x = c.x + std::cos(a) * r, y = c.y + std::sin(a) * r;
				if (x < 4 || y < 4 || x > S - 4 || y > S - 4)
					continue;
				const float w = Mask(3, x, y);
				if (w > 0.12f && w < 0.3f && Free(x, y, 0.3f) && !road[T((int)x, (int)y)])
				{
					vl.work.push_back({ x, y });
					if (rnd() < 0.5f)
						prop(rnd() < 0.5f ? "barrel" : "crate_stack", x + 0.9f, y - 0.6f, Shape::Circle, 0.3f, 0.f, false);
				}
			}
		}
		else if (theme == "market")
		{
			ring(5, 5.5f, 9.5f, [&](float x, float y) {
				prop("tent", x, y, Shape::Box, 1.2f, 1.0f, false);
				reserve(x - 1.2f, y - 1.f, x + 1.19f, y + 0.99f);
				prop(rnd() < 0.5f ? "crate_apple" : "crate_cabbage", x + 1.8f, y + 1.3f, Shape::Box, 0.35f, 0.35f, false);
				vl.work.push_back({ x, y + 1.9f });
			});
			ring(8, 5.f, vd.radius - 2.f, [&](float x, float y) {
				prop(rnd() < 0.4f ? "barrel" : "crate_stack", x, y, Shape::Circle, 0.3f, 0.f, false);
			});
		}
		else if (theme == "stone")
		{
			ring(10, 6.f, vd.radius, [&](float x, float y) {
				prop(rnd() < 0.5f ? "rock_a" : "rock_b", x, y, Shape::Circle, 0.32f, 0.f, false);
			});
			ring(4, 7.f, vd.radius - 2.f, [&](float x, float y) {
				// small kitchen gardens behind low fences
				for (int k = 0; k < 3; ++k)
				{
					const int ci = addObject("cabbage", x + k * 0.85f, y, Shape::None, 0.f, 0.f);
					if (ci >= 0)
						m_Objects[ci].flat = true;
				}
				addObject("fence_x", x + 0.9f, y - 0.6f, Shape::Box, 0.5f, 0.1f);
				vl.work.push_back({ x + 0.9f, y + 0.9f });
			});
		}
		if (vl.work.empty())
			for (const HouseSlot& h : vl.houses)
				vl.work.push_back(h.door);
		ring(5, 3.5f, vd.radius - 1.f, [&](float x, float y) { prop("lamp", x, y, Shape::Circle, 0.18f, 0.f, false); });
		ring(theme == "market" ? 2 : 4, 6.f, vd.radius, [&](float x, float y) {
			prop(rnd() < 0.5f ? "bush_flower" : "bush_flower2", x, y, Shape::Circle, 0.35f, 0.f, false);
		});
	}
	// new game: in front of the hub's hall (or the plaza)
	if (V > 0)
	{
		const VillageLayout& h = out.villages[0];
		out.start = h.hall.x != 0.f ? Vec2{ h.hall.x - 1.2f, h.hall.y + 1.5f } : Vec2{ h.center.x + 1.f, h.center.y + 3.f };
		// the bus stop to the other students' worlds: a free spot a few steps from the start
		static const float OFFS[][2] = { { 3.2f, 1.2f }, { -3.4f, 1.4f }, { 3.6f, 3.2f }, { -3.6f, 3.4f }, { 1.2f, 4.2f }, { 4.6f, -0.4f } };
		for (const auto& o : OFFS)
		{
			const float bx = out.start.x + o[0], by = out.start.y + o[1];
			if (!areaFree(bx - 0.5f, by - 0.5f, bx + 0.5f, by + 0.5f))
				continue;
			if (prop("bus_sign", bx, by, Shape::Circle, 0.18f, 0.f, false) >= 0)
			{
				out.busStop = { bx, by };
				out.hasBusStop = true;
			}
			break;
		}
	}

	// ---- 4. wilderness blockers -----------------------------------------------
	for (int ty = 0; ty < S; ++ty)
	{
		for (int tx = 0; tx < S; ++tx)
		{
			const int t = T(tx, ty);
			if (waterT[t] || isEdge(tx, ty) || block[t] != B_NONE || nearRoad[t])
				continue;
			const float cx = tx + 0.5f, cy = ty + 0.5f;
			if (villageEdge(cx, cy, nullptr) < 2.f)
				continue;
			const float f = forestAt(cx, cy);
			const int border = std::min(std::min(tx, ty), std::min(S - 1 - tx, S - 1 - ty));
			Block b = B_NONE;
			if (border < 4 && rnd() < 0.55f) b = B_TREE;
			else if (f > 0.56f && rnd() < (f - 0.54f) * 2.0f) b = B_TREE;
			else if (rnd() < 0.008f) b = B_TREE;
			else if (rnd() < 0.009f) b = B_ROCK;
			else if (f > 0.47f && rnd() < 0.03f) b = B_BUSH;
			else if (rnd() < 0.004f) b = B_STUMP;
			else if (rnd() < 0.003f) b = B_LOG;
			block[t] = b;
		}
	}

	// ---- 5. reachability ------------------------------------------------------
	auto open = [&](int t) {
		const int x = t % S, y = t / S;
		return !isEdge(x, y) && (!waterT[t] || m_Bridge[t]) && block[t] == B_NONE;
	};
	std::vector<int> comp((size_t)S * S, -1);
	std::vector<int> compSize;
	int startTile = T((int)out.start.x, (int)out.start.y);
	if (!open(startTile) && V > 0)
		startTile = T((int)(hub.x + 1.f), (int)(hub.y + 2.5f));
	auto label = [&]() {
		std::fill(comp.begin(), comp.end(), -1);
		compSize.clear();
		std::vector<int> stack;
		for (int t = 0; t < S * S; ++t)
		{
			if (comp[t] >= 0 || !open(t))
				continue;
			const int id = (int)compSize.size();
			int count = 0;
			stack.push_back(t);
			comp[t] = id;
			while (!stack.empty())
			{
				const int c = stack.back();
				stack.pop_back();
				++count;
				const int x = c % S, y = c / S;
				const int nb[4][2] = { { x + 1, y }, { x - 1, y }, { x, y + 1 }, { x, y - 1 } };
				for (const auto& n : nb)
				{
					if (n[0] < 0 || n[1] < 0 || n[0] >= S || n[1] >= S)
						continue;
					const int nt = T(n[0], n[1]);
					if (comp[nt] < 0 && open(nt))
					{
						comp[nt] = id;
						stack.push_back(nt);
					}
				}
			}
			compSize.push_back(count);
		}
		return comp[startTile];
	};
	auto carveTile = [&](int x, int y, bool alongX) {
		if (x < 0 || y < 0 || x >= S || y >= S || isEdge(x, y))
			return;
		const int t = T(x, y);
		if (block[t] == B_RESERVED)
			return;
		block[t] = B_NONE;
		if (waterT[t] && Mask(3, x + 0.5f, y + 0.5f) < 0.9f)
		{
			// shallow shore: fill it in with sand rather than laying a lone plank on the beach
			for (int my = y * MASK_RES - 1; my <= (y + 1) * MASK_RES; ++my)
				for (int mx = x * MASK_RES - 1; mx <= (x + 1) * MASK_RES; ++mx)
					if (mx >= 0 && my >= 0 && mx < NM && my < NM)
					{
						float& a = m_Mask[3][(size_t)my * NM + mx];
						a = std::min(a, 0.36f);
					}
			waterT[t] = 0;
		}
		if (waterT[t])
		{
			if (!m_Bridge[t])
				++out.bridges;
			m_Bridge[t] = alongX ? 1 : 2;
		}
		else
			Paint(0, x + 0.5f, y + 0.5f, 0.8f, 0.5f);
	};
	auto carvePath = [&](const std::vector<int>& path) {
		for (size_t i = 0; i < path.size(); ++i)
		{
			const int t = path[i];
			const int other = i + 1 < path.size() ? path[i + 1] : (i > 0 ? path[i - 1] : t);
			const bool alongX = std::abs(other - t) == 1;
			const int x = t % S, y = t / S;
			carveTile(x, y, alongX);
			if (alongX)
				carveTile(x, y + 1, true);
			else
				carveTile(x + 1, y, false);
		}
	};
	auto terrainCost = [&](int t) {
		if (block[t] == B_RESERVED)
			return 1 << 29;
		const int jitter = (int)(Rand2(t % S, t / S, seed ^ 0xA5A5u) * 3.f);
		if (open(t))
			return 2 + jitter;
		if (waterT[t])
			return 12 + jitter;
		return 7 + jitter;
	};
	for (int iter = 0; iter < 600; ++iter)
	{
		const int mainId = label();
		bool anyBig = false;
		for (int t = 0; t < S * S; ++t)
		{
			const int c = comp[t];
			if (c < 0 || c == mainId)
				continue;
			if (compSize[c] < POCKET_TILES)
			{
				block[t] = B_BUSH;
				++out.filledPockets;
			}
			else
				anyBig = true;
		}
		if (!anyBig)
			break;
		label();
		const int mainNow = comp[startTile];
		std::vector<int> sources;
		for (int t = 0; t < S * S; ++t)
			if (comp[t] == mainNow)
				sources.push_back(t);
		const std::vector<int> path = cheapestPath(sources,
			[&](int t) { return comp[t] >= 0 && comp[t] != mainNow; },
			[&](int t) { return comp[t] >= 0 ? 1 : terrainCost(t); });
		if (path.empty())
			break;
		carvePath(path);
		++out.carvedPaths;
	}
	{
		const int mainId = label();
		for (int t = 0; t < S * S; ++t)
			if (comp[t] >= 0 && comp[t] != mainId && block[t] != B_RESERVED)
			{
				block[t] = B_BUSH;   // cannot happen after the carve loop; kept as a hard guarantee
				++out.filledPockets;
			}
	}
	auto computeDistances = [&]() {
		std::fill(m_Distance.begin(), m_Distance.end(), -1);
		for (int t = 0; t < S * S; ++t)
			m_Open[t] = open(t) ? 1 : 0;
		std::queue<int> q;
		m_Distance[startTile] = 0;
		q.push(startTile);
		while (!q.empty())
		{
			const int c = q.front();
			q.pop();
			const int x = c % S, y = c / S;
			const int nb[4][2] = { { x + 1, y }, { x - 1, y }, { x, y + 1 }, { x, y - 1 } };
			for (const auto& n : nb)
			{
				if (n[0] < 0 || n[1] < 0 || n[0] >= S || n[1] >= S)
					continue;
				const int nt = T(n[0], n[1]);
				if (m_Open[nt] && m_Distance[nt] < 0)
				{
					m_Distance[nt] = m_Distance[c] + 1;
					q.push(nt);
				}
			}
		}
	};
	computeDistances();

	auto surroundedByOpen = [&](int x, int y) {
		for (int oy = -1; oy <= 1; ++oy)
			for (int ox = -1; ox <= 1; ++ox)
			{
				const int nx = x + ox, ny = y + oy;
				if (nx < 0 || ny < 0 || nx >= S || ny >= S)
					return false;
				const int nt = T(nx, ny);
				if (!m_Open[nt] || m_Bridge[nt])
					return false;
			}
		return true;
	};

	// ---- 6a. chests: deep in the wilds, a blocker whose 3x3 is open never cuts a corridor ----
	{
		std::vector<int> cands;
		for (int t = 0; t < S * S; ++t)
		{
			const int x = t % S, y = t / S;
			if (m_Distance[t] >= 0 && !nearRoad[t] && surroundedByOpen(x, y) && villageEdge(x + 0.5f, y + 0.5f, nullptr) > 16.f)
				cands.push_back(t);
		}
		std::shuffle(cands.begin(), cands.end(), rng);
		for (int t : cands)
		{
			if ((int)out.chests.size() >= chestCount)
				break;
			const Vec2 p = { t % S + 0.5f, t / S + 0.5f };
			bool spaced = true;
			for (const Vec2& q : out.chests)
				spaced = spaced && Dist(p, q) > 40.f;
			if (!spaced)
				continue;
			out.chests.push_back(p);
			out.chestObjects.push_back(addObject("chest_closed", p.x, p.y, Shape::Box, 0.45f, 0.31f));
			block[t] = B_RESERVED;
		}
	}
	computeDistances();

	// ---- 6b. monster spawn pools banded by distance from the hub ---------------
	{
		std::vector<int> cands;
		for (int t = 0; t < S * S; ++t)
		{
			const int x = t % S, y = t / S;
			if (m_Open[t] && !m_Bridge[t] && !nearRoad[t] && villageEdge(x + 0.5f, y + 0.5f, nullptr) > 12.f)
				cands.push_back(t);
		}
		std::shuffle(cands.begin(), cands.end(), rng);
		const int types = (int)population.size();
		std::vector<Vec2> taken;
		int band = 0;
		for (int i = 0; i < types; ++i)
		{
			const std::string& id = population[i].first;
			const int count = population[i].second;
			const bool elite = i == types - 1 && count <= 6;
			std::vector<Vec2> pool;
			for (int t : cands)
			{
				const int x = t % S, y = t / S;
				const Vec2 p = { x + 0.5f, y + 0.5f };
				const float dh = Dist(p, hub);
				if (elite)
				{
					if (villageEdge(p.x, p.y, nullptr) > 32.f && surroundedByOpen(x, y))
						pool.push_back(p);
				}
				else
				{
					const float lo = 22.f + band * 24.f, hi = lo + 95.f;
					if (dh >= lo && dh <= hi)
						pool.push_back(p);
				}
				if (pool.size() >= 900)
					break;
			}
			if (!elite)
				++band;
			if (pool.empty())
				for (int t : cands)
				{
					pool.push_back({ t % S + 0.5f, t / S + 0.5f });
					if (pool.size() >= 300)
						break;
				}
			int placed = 0;
			for (const Vec2& p : pool)
			{
				if (placed >= count)
					break;
				bool spaced = true;
				for (const Vec2& q : taken)
					if (Dist(p, q) < (elite ? 40.f : 3.4f))
					{
						spaced = false;
						break;
					}
				if (!spaced)
					continue;
				out.monsters.push_back({ id, p.x, p.y });
				taken.push_back(p);
				++placed;
			}
			out.spawnPools.push_back({ id, pool });
		}
	}

	// ---- 6c. objects & decoration -----------------------------------------------
	const char* broadleaf[] = { "tree_a", "tree_b", "tree_c" };
	const char* pines[] = { "tree_pine", "tree_pine2" };
	const char* bushes[] = { "bush", "bush_flower", "bush_flower2" };
	auto treeSprite = [&](float x, float y) {
		const float f = forestAt(x, y);
		const bool pine = f > 0.6f ? rnd() < 0.65f : rnd() < 0.15f;
		return pine ? pines[(int)(rnd() * 2) % 2] : broadleaf[(int)(rnd() * 3) % 3];
	};
	for (int ty = -8; ty < S + 8; ++ty)
	{
		for (int tx = -8; tx < S + 8; ++tx)
		{
			const bool inside = tx >= 0 && ty >= 0 && tx < S && ty < S;
			const float jx = (Rand2(tx, ty, seed + 1u) - 0.5f) * 0.3f, jy = (Rand2(tx, ty, seed + 2u) - 0.5f) * 0.3f;
			const float x = tx + 0.5f + jx, y = ty + 0.5f + jy;
			if (!inside || isEdge(tx, ty))
			{
				if (inside && waterT[T(tx, ty)])
					continue;
				if (rnd() < (inside ? 0.62f : 0.5f))
				{
					const int idx = addObject(treeSprite(x, y), x, y, Shape::None, 0.f, 0.f);
					if (idx >= 0)
						m_Objects[idx].sway = 1.0f;
				}
				continue;
			}
			const int t = T(tx, ty);
			int idx = -1;
			switch (block[t])
			{
			case B_TREE:
				idx = addObject(treeSprite(x, y), x, y, Shape::Circle, 0.38f, 0.f);
				if (idx >= 0)
					m_Objects[idx].sway = 1.2f;
				m_TreeTiles[t] = 1;
				break;
			case B_ROCK:
				addObject(rnd() < 0.6f ? "rock_a" : "rock_b", x, y, Shape::Circle, 0.34f, 0.f);
				break;
			case B_BUSH:
				idx = addObject(bushes[(int)(rnd() * 3) % 3], x, y, Shape::Circle, 0.36f, 0.f);
				if (idx >= 0)
					m_Objects[idx].sway = 0.8f;
				break;
			case B_STUMP:
				addObject("stump", x, y, Shape::Circle, 0.3f, 0.f);
				break;
			case B_LOG:
				addObject("log", tx + 0.5f, ty + 0.5f, Shape::Box, 0.45f, 0.22f);
				break;
			default:
				break;
			}
			if (block[t] != B_NONE)
				continue;
			if (m_Bridge[t])
			{
				const int bi = addObject(m_Bridge[t] == 1 ? "bridge_x" : "bridge_y", tx + 0.5f, ty + 0.5f, Shape::None, 0.f, 0.f);
				if (bi >= 0)
					m_Objects[bi].flat = true;
				continue;
			}
			const float cx = tx + 0.5f, cy = ty + 0.5f;
			auto decor = [&](const char* name, bool flat, float sway) {
				const float dx = cx + (rnd() - 0.5f) * 0.8f, dy = cy + (rnd() - 0.5f) * 0.8f;
				const int di = addObject(name, dx, dy, Shape::None, 0.f, 0.f);
				if (di >= 0)
				{
					m_Objects[di].flat = flat;
					m_Objects[di].flip = rnd() < 0.5f;
					m_Objects[di].sway = sway;
				}
			};
			if (waterT[t])
			{
				if (Mask(3, cx, cy) > 0.85f && rnd() < 0.05f)
					decor(rnd() < 0.3f ? "lily_flower" : "lily", true, 0.f);
				continue;
			}
			if (Mask(0, cx, cy) > 0.4f || Mask(1, cx, cy) > 0.3f || m_Occupied[t] || road[t])
				continue;
			const bool village = villageEdge(cx, cy, nullptr) < 0.f;
			const float wet = maxWater(tx, ty);
			if (wet > 0.12f && rnd() < 0.3f)
				decor("reeds", false, 3.f);
			else if (Mask(2, cx, cy) > 0.5f)
			{
				const float r = rnd();
				if (r < 0.05f) decor(rnd() < 0.5f ? "mushroom_patch" : "mushroom_patch2", false, 0.f);
				else if (r < 0.12f) decor("fern", false, 1.5f);
				else if (r < 0.16f) decor(rnd() < 0.5f ? "tall_grass" : "tall_grass2", false, 3.5f);
				else if (r < 0.22f) decor("grass_tuft2", true, 2.5f);
			}
			else
			{
				const float r = rnd();
				if (r < 0.10f) decor(rnd() < 0.5f ? "grass_tuft" : "grass_tuft2", true, 2.5f);
				else if (r < (village ? 0.22f : 0.16f)) decor(rnd() < 0.34f ? "flowers_a" : (rnd() < 0.5f ? "flowers_b" : "flowers_c"), true, 1.5f);
				else if (!village && r < 0.21f) decor(rnd() < 0.5f ? "tall_grass" : "tall_grass2", false, 4.f);
			}
		}
	}

	// ---- seal ---------------------------------------------------------------------
	// The tile grid is conservative; walk the finished map with the runtime collision test from the
	// start and close every walkable spot it cannot reach (water stays water, anything else a bush).
	{
		const float px = startTile % S + 0.5f, py = startTile / S + 0.5f;
		std::vector<unsigned char> seen;
		for (int pass = 0; pass < 3; ++pass)
		{
			CollisionReachable(px, py, seen);
			int sealed = 0;
			for (int ty = 3; ty < S - 3; ++ty)
			{
				for (int tx = 3; tx < S - 3; ++tx)
				{
					const int t = T(tx, ty);
					if (seen[t] || Blocked(tx + 0.5f, ty + 0.5f, 0.3f))
						continue;
					if (waterT[t] || maxWater(tx, ty) > 0.2f)
					{
						for (int my = ty * MASK_RES; my < (ty + 1) * MASK_RES; ++my)
							for (int mx = tx * MASK_RES; mx < (tx + 1) * MASK_RES; ++mx)
							{
								float& a = m_Mask[3][(size_t)my * NM + mx];
								a = std::max(a, 0.62f);
							}
					}
					else
					{
						const int bi = addObject(bushes[(int)(rnd() * 3) % 3], tx + 0.5f, ty + 0.5f, Shape::Circle, 0.45f, 0.f);
						if (bi >= 0)
							m_Objects[bi].sway = 0.8f;
						m_Open[t] = 0;
					}
					++sealed;
				}
			}
			out.filledPockets += sealed;
			if (sealed == 0)
				break;
		}
	}

	// ---- textures -----------------------------------------------------------------
	UploadMask(renderer);
	std::vector<unsigned char> mp((size_t)S * S * 4);
	for (int ty = 0; ty < S; ++ty)
	{
		for (int tx = 0; tx < S; ++tx)
		{
			const int t = T(tx, ty);
			const float cx = tx + 0.5f, cy = ty + 0.5f;
			int r = 104, g = 156, b = 82;
			if (Mask(2, cx, cy) > 0.5f) { r = 84; g = 132; b = 74; }
			if (block[t] == B_TREE || isEdge(tx, ty)) { r = 54; g = 100; b = 64; }
			if (block[t] == B_ROCK) { r = 150; g = 150; b = 150; }
			if (waterT[t]) { r = 84; g = 150; b = 196; }
			if (Mask(0, cx, cy) > 0.5f && !waterT[t]) { r = 214; g = 182; b = 128; }
			if (Mask(1, cx, cy) > 0.5f) { r = 214; g = 206; b = 190; }
			if (m_Bridge[t]) { r = 176; g = 128; b = 84; }
			if (m_BuildingTiles[t]) { r = 196; g = 104; b = 86; }
			const int d = std::min(std::min(tx, ty), std::min(S - 1 - tx, S - 1 - ty));
			const float shade = d < 8 ? 0.72f + 0.035f * d : 1.f;
			mp[(size_t)t * 4 + 0] = (unsigned char)(r * shade);
			mp[(size_t)t * 4 + 1] = (unsigned char)(g * shade);
			mp[(size_t)t * 4 + 2] = (unsigned char)(b * shade);
			mp[(size_t)t * 4 + 3] = 255;
		}
	}
	renderer->DeleteTexture(m_MiniTex);
	m_MiniTex = renderer->CreateTexture(S, S, mp.data(), false, true);
	BuildChunks();
	BuildNavGrid();

	int openTiles = 0, waterTiles = 0, reachable = 0, houses = 0;
	for (int t = 0; t < S * S; ++t)
	{
		openTiles += m_Open[t];
		waterTiles += waterT[t];
		reachable += m_Distance[t] >= 0;
	}
	for (const VillageLayout& vl : out.villages)
		houses += (int)vl.houses.size();
	std::cout << "Overworld seed " << seed << ": " << S << "x" << S << ", villages " << V << ", houses " << houses
		<< ", roads " << out.roads.size() << ", open " << openTiles << ", reachable " << reachable
		<< ", water " << waterTiles << ", bridges " << out.bridges << ", carved paths " << out.carvedPaths
		<< ", filled pockets " << out.filledPockets << ", monsters " << out.monsters.size()
		<< ", chests " << out.chests.size() << ", objects " << m_Objects.size() << "\n";
}

void World::CollisionReachable(float startX, float startY, std::vector<unsigned char>& seen) const
{
	const int S = m_Size;
	const float r = 0.3f;
	seen.assign((size_t)S * S, 0);
	std::queue<int> q;
	const int st = (int)startY * S + (int)startX;
	seen[st] = 1;
	q.push(st);
	while (!q.empty())
	{
		const int c = q.front();
		q.pop();
		const int x = c % S, y = c / S;
		const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (const auto& d : nb)
		{
			const int nx = x + d[0], ny = y + d[1];
			if (nx < 0 || ny < 0 || nx >= S || ny >= S || seen[(size_t)ny * S + nx])
				continue;
			if (Blocked(nx + 0.5f, ny + 0.5f, r))
				continue;
			// the step between the two centers must be passable as well
			if (Blocked(x + 0.5f + d[0] * 0.5f, y + 0.5f + d[1] * 0.5f, r))
				continue;
			seen[(size_t)ny * S + nx] = 1;
			q.push(ny * S + nx);
		}
	}
}

int World::CountUnreachableWalkable(float startX, float startY, int* walkableOut) const
{
	const int S = m_Size;
	std::vector<unsigned char> seen;
	CollisionReachable(startX, startY, seen);
	int walkable = 0, unreachable = 0;
	for (int ty = 3; ty < S - 3; ++ty)
	{
		for (int tx = 3; tx < S - 3; ++tx)
		{
			if (Blocked(tx + 0.5f, ty + 0.5f, 0.3f))
				continue;
			++walkable;
			if (!seen[(size_t)ty * S + tx])
				++unreachable;
		}
	}
	if (walkableOut)
		*walkableOut = walkable;
	return unreachable;
}
