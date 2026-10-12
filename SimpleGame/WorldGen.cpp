#include "stdafx.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <queue>
#include <random>

// Procedural hunting field.
//
//  1. Terrain mask from value-noise fBm: lakes, an optional meandering river, forest floor, bare dirt.
//  2. Tile grid: water tiles, map edge, and blockers (trees/rocks/bushes/logs) from forest density.
//  3. Reachability pass — the guarantee that no walkable area is cut off:
//       label 4-connected walkable components; pockets smaller than POCKET_TILES are filled with
//       bushes (so they are not walkable at all); every larger component is joined to the spawn
//       component along the cheapest multi-source Dijkstra path, carved two tiles wide. Carving
//       removes blockers and turns water into bridge tiles. Repeat until one component remains.
//  4. Trails from the camp, camp props, chests (only where they cannot block a corridor),
//     monster spawns banded by path distance, decoration, minimap.

namespace
{
	const int POCKET_TILES = 10;
	const float CLEARING_RADIUS = 8.f;

	enum Block : unsigned char { B_NONE, B_TREE, B_ROCK, B_BUSH, B_STUMP, B_LOG, B_CAMP };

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
}

void World::BuildField(Renderer* renderer, const Atlas& atlas, uint32_t seed, int size,
	const std::vector<std::pair<std::string, int>>& population, int chestCount, FieldLayout& out)
{
	Reset(size);
	const int S = size;
	const int NM = m_MaskN;
	out = FieldLayout();
	out.seed = seed;

	std::mt19937 rng(seed);
	std::uniform_real_distribution<float> uni(0.f, 1.f);
	auto rnd = [&]() { return uni(rng); };
	auto T = [S](int x, int y) { return y * S + x; };

	const float spx = S * 0.5f + (rnd() - 0.5f) * 12.f;
	const float spy = S * 0.5f + (rnd() - 0.5f) * 12.f;
	out.spawn = { spx, spy };

	const uint32_t sWater = seed * 7u + 11u, sForest = seed * 13u + 5u, sDirt = seed * 17u + 3u;

	// ---- 1. terrain mask ---------------------------------------------------
	for (int my = 0; my < NM; ++my)
	{
		for (int mx = 0; mx < NM; ++mx)
		{
			const float wx = (mx + 0.5f) / MASK_RES, wy = (my + 0.5f) / MASK_RES;
			const size_t i = (size_t)my * NM + mx;
			float w = Fbm(wx * 0.045f, wy * 0.045f, 4, sWater);
			const float dSpawn = std::hypot(wx - spx, wy - spy);
			const float edge = std::min(std::min(wx, wy), std::min(S - wx, S - wy));
			w -= (1.f - Smooth(8.f, 16.f, dSpawn)) * 0.4f;
			w -= (1.f - Smooth(5.f, 12.f, edge)) * 0.35f;
			m_Mask[3][i] = Smooth(0.60f, 0.67f, w);
			m_Mask[2][i] = Smooth(0.51f, 0.60f, Fbm(wx * 0.06f, wy * 0.06f, 4, sForest));
			m_Mask[0][i] = Smooth(0.66f, 0.73f, Fbm(wx * 0.11f, wy * 0.11f, 3, sDirt)) * 0.9f;
		}
	}
	if (rnd() < 0.65f)
	{
		const bool horizontal = rnd() < 0.5f;
		const float base = S * (0.28f + 0.44f * rnd());
		const uint32_t sRiver = seed * 31u + 7u;
		for (float t = 6.f; t < S - 6.f; t += 0.35f)
		{
			const float off = base + (Fbm(t * 0.035f, 3.7f, 3, sRiver) - 0.5f) * 46.f;
			const float px = horizontal ? t : off, py = horizontal ? off : t;
			if (std::hypot(px - spx, py - spy) < CLEARING_RADIUS + 4.f)
				continue;
			Paint(3, px, py, 1.25f + ValueNoise(t * 0.08f, 1.3f, sRiver) * 0.8f, 0.9f);
		}
	}
	for (int my = 0; my < NM; ++my)
	{
		for (int mx = 0; mx < NM; ++mx)
		{
			const float wx = (mx + 0.5f) / MASK_RES, wy = (my + 0.5f) / MASK_RES;
			const float d = std::hypot(wx - spx, wy - spy);
			float& a = m_Mask[3][(size_t)my * NM + mx];
			a = std::min(a, Smooth(CLEARING_RADIUS - 1.f, CLEARING_RADIUS + 2.f, d));
		}
	}

	// ---- 2. tile grid ------------------------------------------------------
	std::vector<unsigned char> water((size_t)S * S, 0), block((size_t)S * S, B_NONE);
	auto isEdge = [S](int x, int y) { return x < 3 || y < 3 || x >= S - 3 || y >= S - 3; };
	auto maxWater = [&](int tx, int ty) {
		float m = 0.f;
		for (int oy = 0; oy < MASK_RES; ++oy)
			for (int ox = 0; ox < MASK_RES; ++ox)
				m = std::max(m, m_Mask[3][(size_t)(ty * MASK_RES + oy) * NM + tx * MASK_RES + ox]);
		return m;
	};
	for (int ty = 0; ty < S; ++ty)
	{
		for (int tx = 0; tx < S; ++tx)
		{
			if (maxWater(tx, ty) >= 0.45f)
			{
				water[T(tx, ty)] = 1;
				continue;
			}
			if (isEdge(tx, ty))
				continue;
			const float cx = tx + 0.5f, cy = ty + 0.5f;
			if (std::hypot(cx - spx, cy - spy) < CLEARING_RADIUS)
				continue;
			const float f = Fbm(cx * 0.06f, cy * 0.06f, 4, sForest);
			const int border = std::min(std::min(tx, ty), std::min(S - 1 - tx, S - 1 - ty));
			Block b = B_NONE;
			// kept fairly sparse so monsters (elites especially) stay visible between trees
			if (border < 4 && rnd() < 0.55f) b = B_TREE;
			else if (f > 0.56f && rnd() < (f - 0.54f) * 2.2f) b = B_TREE;
			else if (rnd() < 0.008f) b = B_TREE;
			else if (rnd() < 0.010f) b = B_ROCK;
			else if (f > 0.47f && rnd() < 0.035f) b = B_BUSH;
			else if (rnd() < 0.005f) b = B_STUMP;
			else if (rnd() < 0.004f) b = B_LOG;
			block[T(tx, ty)] = b;
		}
	}

	auto open = [&](int t) {
		const int x = t % S, y = t / S;
		return !isEdge(x, y) && (!water[t] || m_Bridge[t]) && block[t] == B_NONE;
	};

	// ---- 3. reachability ---------------------------------------------------
	std::vector<int> comp((size_t)S * S, -1);
	std::vector<int> compSize;
	const int spawnTile = T((int)spx, (int)spy);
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
		return comp[spawnTile];
	};

	auto carveTile = [&](int x, int y, bool alongX) {
		if (x < 0 || y < 0 || x >= S || y >= S || isEdge(x, y))
			return;
		const int t = T(x, y);
		block[t] = B_NONE;
		if (water[t] && Mask(3, x + 0.5f, y + 0.5f) < 0.9f)
		{
			// shallow shore: fill it in with sand rather than laying a lone plank on the beach
			for (int my = y * MASK_RES - 1; my <= (y + 1) * MASK_RES; ++my)
				for (int mx = x * MASK_RES - 1; mx <= (x + 1) * MASK_RES; ++mx)
					if (mx >= 0 && my >= 0 && mx < NM && my < NM)
					{
						float& a = m_Mask[3][(size_t)my * NM + mx];
						a = std::min(a, 0.36f);
					}
			water[t] = 0;
		}
		if (water[t])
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
			// two tiles wide so bridges and forest trails are comfortable to walk
			if (alongX)
				carveTile(x, y + 1, true);
			else
				carveTile(x + 1, y, false);
		}
	};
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
				const int nd = n.first + enterCost(nt);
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
	auto terrainCost = [&](int t) {
		const int jitter = (int)(Rand2(t % S, t / S, seed ^ 0xA5A5u) * 3.f);
		if (open(t))
			return 2 + jitter;
		if (water[t])
			return 12 + jitter;
		return 7 + jitter;
	};

	for (int iter = 0; iter < 400; ++iter)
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
		const int mainNow = comp[spawnTile];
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

	// trails from the camp toward the far corners of the map (they only ever remove blockers)
	{
		std::vector<int> campTiles = { spawnTile };
		for (int k = 0; k < 3; ++k)
		{
			const float ang = rnd() * 6.2832f / 3.f + k * 6.2832f / 3.f;
			const int gx = std::min(S - 6, std::max(5, (int)(spx + std::cos(ang) * S * 0.42f)));
			const int gy = std::min(S - 6, std::max(5, (int)(spy + std::sin(ang) * S * 0.42f)));
			const int goal = T(gx, gy);
			if (water[goal])
				continue;
			const std::vector<int> path = cheapestPath(campTiles, [&](int t) { return t == goal; }, terrainCost);
			carvePath(path);
		}
	}

	// ---- camp --------------------------------------------------------------
	Paint(0, spx, spy, 4.2f, 1.6f);
	out.campfire = { spx + 1.6f, spy - 1.4f };
	Paint(1, out.campfire.x, out.campfire.y, 1.0f, 0.3f);
	out.gate = { spx - 1.2f, spy + 4.8f };

	auto addObject = [&](const char* name, float x, float y, Shape shape, float a, float b) -> int {
		const Sprite* s = atlas.Get(name);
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
	auto blockArea = [&](float x0, float y0, float x1, float y1) {
		for (int ty = (int)std::floor(y0); ty <= (int)std::floor(y1); ++ty)
			for (int tx = (int)std::floor(x0); tx <= (int)std::floor(x1); ++tx)
				if (tx >= 0 && ty >= 0 && tx < S && ty < S)
					block[T(tx, ty)] = B_CAMP;
	};
	{
		const float tx0 = spx - 5.2f, ty0 = spy - 3.6f;
		addObject("tent", tx0 + 1.2f, ty0 + 1.0f, Shape::Box, 1.2f, 1.0f);
		blockArea(tx0, ty0, tx0 + 2.39f, ty0 + 1.99f);
		addObject("campfire", out.campfire.x, out.campfire.y, Shape::Circle, 0.42f, 0.f);
		blockArea(out.campfire.x - 0.3f, out.campfire.y - 0.3f, out.campfire.x + 0.3f, out.campfire.y + 0.3f);
		addObject("log", spx + 3.3f, spy - 0.4f, Shape::Box, 0.45f, 0.22f);
		addObject("crate_stack", spx - 2.2f, spy - 3.9f, Shape::Box, 0.35f, 0.35f);
		addObject("barrel", spx - 1.6f, spy - 3.0f, Shape::Circle, 0.28f, 0.f);
		addObject("sign_field", spx + 2.4f, spy + 2.6f, Shape::Circle, 0.18f, 0.f);
		addObject("gate_village", out.gate.x, out.gate.y, Shape::None, 0.f, 0.f);
	}

	// ---- final reachability check + path distances ---------------------------
	{
		const int mainId = label();
		for (int t = 0; t < S * S; ++t)
		{
			if (comp[t] >= 0 && comp[t] != mainId)
			{
				block[t] = B_BUSH;   // cannot happen after the carve loop; kept as a hard guarantee
				++out.filledPockets;
			}
		}
	}
	auto computeDistances = [&]() {
		std::fill(m_Distance.begin(), m_Distance.end(), -1);
		for (int t = 0; t < S * S; ++t)
			m_Open[t] = open(t) ? 1 : 0;
		std::queue<int> q;
		m_Distance[spawnTile] = 0;
		q.push(spawnTile);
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
	int maxDist = 1;
	for (int d : m_Distance)
		maxDist = std::max(maxDist, d);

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

	// ---- chests: a blocker whose 3x3 neighbourhood is open can never cut a corridor ----
	{
		std::vector<int> cands;
		for (int t = 0; t < S * S; ++t)
			if (m_Distance[t] >= 22 && surroundedByOpen(t % S, t / S))
				cands.push_back(t);
		std::sort(cands.begin(), cands.end(), [&](int a, int b) { return m_Distance[a] > m_Distance[b]; });
		cands.resize(std::max<size_t>(std::min(cands.size(), (size_t)chestCount), cands.size() * 2 / 5));
		std::shuffle(cands.begin(), cands.end(), rng);
		for (int t : cands)
		{
			if ((int)out.chests.size() >= chestCount)
				break;
			const Vec2 p = { t % S + 0.5f, t / S + 0.5f };
			bool spaced = true;
			for (const Vec2& c : out.chests)
				spaced = spaced && std::hypot(c.x - p.x, c.y - p.y) > 16.f;
			if (!spaced)
				continue;
			out.chests.push_back(p);
			out.chestObjects.push_back(addObject("chest_closed", p.x, p.y, Shape::Box, 0.45f, 0.31f));
			block[t] = B_CAMP;
		}
	}
	computeDistances();

	// ---- monster spawns banded by walking distance from the camp ----------------
	{
		std::vector<int> cands;
		for (int t = 0; t < S * S; ++t)
			if (m_Open[t] && !m_Bridge[t] && m_Distance[t] >= 9)
				cands.push_back(t);
		std::vector<Vec2> taken;
		const int types = (int)population.size();
		for (int i = 0; i < types; ++i)
		{
			const std::string& id = population[i].first;
			const int count = population[i].second;
			if (count == 1 && i == types - 1)
			{
				// the elite waits in the farthest open clearing
				int best = -1;
				for (int t : cands)
					if (surroundedByOpen(t % S, t / S) && (best < 0 || m_Distance[t] > m_Distance[best]))
						best = t;
				if (best >= 0)
				{
					out.monsters.push_back({ id, best % S + 0.5f, best / S + 0.5f });
					taken.push_back({ best % S + 0.5f, best / S + 0.5f });
				}
				continue;
			}
			const float lo = 0.04f + i * 0.2f, hi = std::min(1.f, lo + 0.5f);
			std::vector<int> band;
			for (int t : cands)
			{
				const float r = (float)m_Distance[t] / maxDist;
				if (r >= lo && r <= hi)
					band.push_back(t);
			}
			std::shuffle(band.begin(), band.end(), rng);
			if ((int)band.size() < count * 3)
			{
				band = cands;
				std::shuffle(band.begin(), band.end(), rng);
			}
			int placed = 0;
			for (int t : band)
			{
				if (placed >= count)
					break;
				const Vec2 p = { t % S + 0.5f, t / S + 0.5f };
				bool spaced = true;
				for (const Vec2& q : taken)
					spaced = spaced && std::hypot(q.x - p.x, q.y - p.y) > 3.2f;
				for (const Vec2& c : out.chests)
					spaced = spaced && std::hypot(c.x - p.x, c.y - p.y) > 2.5f;
				if (!spaced)
					continue;
				out.monsters.push_back({ id, p.x, p.y });
				taken.push_back(p);
				++placed;
			}
		}
	}

	// ---- 4. objects & decoration ---------------------------------------------
	const char* broadleaf[] = { "tree_a", "tree_b", "tree_c" };
	const char* pines[] = { "tree_pine", "tree_pine2" };
	const char* bushes[] = { "bush", "bush_flower", "bush_flower2" };
	auto treeSprite = [&](float x, float y) {
		const float f = Fbm(x * 0.06f, y * 0.06f, 4, sForest);
		const bool pine = f > 0.58f ? rnd() < 0.6f : rnd() < 0.15f;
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
				if (inside && water[T(tx, ty)])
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
				idx = addObject(rnd() < 0.6f ? "rock_a" : "rock_b", x, y, Shape::Circle, 0.34f, 0.f);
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
			if (water[t])
			{
				if (Mask(3, cx, cy) > 0.85f && rnd() < 0.05f)
					decor(rnd() < 0.3f ? "lily_flower" : "lily", true, 0.f);
				continue;
			}
			if (std::hypot(cx - spx, cy - spy) < 3.f || Mask(0, cx, cy) > 0.4f)
				continue;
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
				else if (r < 0.16f) decor(rnd() < 0.34f ? "flowers_a" : (rnd() < 0.5f ? "flowers_b" : "flowers_c"), true, 1.5f);
				else if (r < 0.21f) decor(rnd() < 0.5f ? "tall_grass" : "tall_grass2", false, 4.f);
			}
		}
	}

	// ---- seal --------------------------------------------------------------------
	// The tile grid is conservative: a tile counts as water if any of its texels is wet, so a
	// dry sandbar inside a "water" tile can be walkable for the real collision test while no path
	// reaches it. Walk the finished map with the runtime collision check from the player start and
	// flood every unreachable walkable spot (water tiles become water, anything else gets a bush).
	{
		const float px = spx + 0.5f, py = spy + 1.0f;
		std::vector<unsigned char> seen;
		for (int pass = 0; pass < 4; ++pass)
		{
			CollisionReachable(px, py, seen);
			int sealed = 0;
			for (int ty = 0; ty < S; ++ty)
			{
				for (int tx = 0; tx < S; ++tx)
				{
					const int t = T(tx, ty);
					if (seen[t] || Blocked(tx + 0.5f, ty + 0.5f, 0.3f))
						continue;
					if (tx < 3 || ty < 3 || tx >= S - 3 || ty >= S - 3)
						continue;   // outside the playable area (the edge check blocks it anyway)
					if (water[t] || maxWater(tx, ty) > 0.2f)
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

	// ---- textures -------------------------------------------------------------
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
			if (water[t]) { r = 84; g = 150; b = 196; }
			if (Mask(0, cx, cy) > 0.5f && !water[t]) { r = 204; g = 172; b = 120; }
			if (m_Bridge[t]) { r = 176; g = 128; b = 84; }
			if (block[t] == B_CAMP) { r = 226; g = 206; b = 160; }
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

	int openTiles = 0, waterTiles = 0, reachable = 0;
	for (int t = 0; t < S * S; ++t)
	{
		openTiles += m_Open[t];
		waterTiles += water[t];
		reachable += m_Distance[t] >= 0;
	}
	std::cout << "Field seed " << seed << ": open " << openTiles << ", reachable " << reachable
		<< ", water " << waterTiles << ", bridges " << out.bridges << ", carved paths " << out.carvedPaths
		<< ", filled pockets " << out.filledPockets << ", monsters " << out.monsters.size()
		<< ", chests " << out.chests.size() << "\n";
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
