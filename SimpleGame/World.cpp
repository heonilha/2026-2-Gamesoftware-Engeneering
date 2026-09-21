#include "stdafx.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace
{

	float SmoothStep(float e0, float e1, float x)
	{
		float t = (x - e0) / (e1 - e0);
		t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
		return t * t * (3.f - 2.f * t);
	}
}

void World::Reset(int size)
{
	m_Size = size;
	m_MaskN = size * MASK_RES;
	for (auto& m : m_Mask)
		m.assign((size_t)m_MaskN * m_MaskN, 0.f);
	m_Occupied.assign((size_t)size * size, 0);
	m_BuildingTiles.assign((size_t)size * size, 0);
	m_TreeTiles.assign((size_t)size * size, 0);
	m_Bridge.assign((size_t)size * size, 0);
	m_Open.assign((size_t)size * size, 1);
	m_Distance.assign((size_t)size * size, 0);
	m_Cells.assign((size_t)size * size, std::vector<int>());
	m_Objects.clear();
	m_Roads.clear();
}

void World::Release(Renderer* renderer)
{
	renderer->DeleteTexture(m_MaskTex);
	renderer->DeleteTexture(m_MiniTex);
}

bool World::TileOpen(int tx, int ty) const
{
	if (tx < 0 || ty < 0 || tx >= m_Size || ty >= m_Size)
		return false;
	return m_Open[(size_t)ty * m_Size + tx] != 0;
}

int World::PathDistance(int tx, int ty) const
{
	if (tx < 0 || ty < 0 || tx >= m_Size || ty >= m_Size)
		return -1;
	return m_Distance[(size_t)ty * m_Size + tx];
}

void World::SetObjectSprite(int index, const Sprite* sprite)
{
	if (index >= 0 && index < (int)m_Objects.size())
		m_Objects[index].sprite = sprite;
}

bool World::OnBridge(float x, float y) const
{
	const int tx = (int)std::floor(x), ty = (int)std::floor(y);
	if (tx < 0 || ty < 0 || tx >= m_Size || ty >= m_Size)
		return false;
	return m_Bridge[(size_t)ty * m_Size + tx] != 0;
}

void World::UploadMask(Renderer* renderer)
{
	std::vector<unsigned char> px((size_t)m_MaskN * m_MaskN * 4);
	for (size_t i = 0; i < (size_t)m_MaskN * m_MaskN; ++i)
		for (int c = 0; c < 4; ++c)
			px[i * 4 + c] = (unsigned char)(std::min(1.f, m_Mask[c][i]) * 255.f + 0.5f);
	renderer->DeleteTexture(m_MaskTex);
	m_MaskTex = renderer->CreateTexture(m_MaskN, m_MaskN, px.data(), false, true);
}

// ---------------------------------------------------------------------------
// terrain painting
// ---------------------------------------------------------------------------
void World::Paint(int ch, float cx, float cy, float radius, float soft)
{
	const float reach = radius + soft;
	const int x0 = std::max(0, (int)((cx - reach) * MASK_RES));
	const int x1 = std::min(m_MaskN - 1, (int)((cx + reach) * MASK_RES) + 1);
	const int y0 = std::max(0, (int)((cy - reach) * MASK_RES));
	const int y1 = std::min(m_MaskN - 1, (int)((cy + reach) * MASK_RES) + 1);
	for (int ty = y0; ty <= y1; ++ty)
	{
		for (int tx = x0; tx <= x1; ++tx)
		{
			const float wx = (tx + 0.5f) / MASK_RES - cx;
			const float wy = (ty + 0.5f) / MASK_RES - cy;
			const float v = 1.f - SmoothStep(radius - soft, radius + soft, std::sqrt(wx * wx + wy * wy));
			float& m = m_Mask[ch][(size_t)ty * m_MaskN + tx];
			m = std::max(m, v);
		}
	}
}

void World::PaintRoad(const std::vector<Vec2>& pts, float width)
{
	for (size_t i = 0; i + 1 < pts.size(); ++i)
	{
		const float dx = pts[i + 1].x - pts[i].x;
		const float dy = pts[i + 1].y - pts[i].y;
		const float len = std::sqrt(dx * dx + dy * dy);
		for (float t = 0.f; t <= len; t += 0.3f)
			Paint(0, pts[i].x + dx * t / len, pts[i].y + dy * t / len, width * 0.5f, 0.45f);
	}
	Paint(0, pts.back().x, pts.back().y, width * 0.5f, 0.45f);
}

void World::PaintRect(int ch, float x0, float y0, float x1, float y1, float soft)
{
	const int tx0 = std::max(0, (int)((x0 - soft) * MASK_RES));
	const int tx1 = std::min(m_MaskN - 1, (int)((x1 + soft) * MASK_RES) + 1);
	const int ty0 = std::max(0, (int)((y0 - soft) * MASK_RES));
	const int ty1 = std::min(m_MaskN - 1, (int)((y1 + soft) * MASK_RES) + 1);
	for (int ty = ty0; ty <= ty1; ++ty)
	{
		for (int tx = tx0; tx <= tx1; ++tx)
		{
			const float wx = (tx + 0.5f) / MASK_RES;
			const float wy = (ty + 0.5f) / MASK_RES;
			const float ox = std::max(std::max(x0 - wx, wx - x1), 0.f);
			const float oy = std::max(std::max(y0 - wy, wy - y1), 0.f);
			float sd = std::sqrt(ox * ox + oy * oy);
			if (sd == 0.f)
				sd = -std::min(std::min(wx - x0, x1 - wx), std::min(wy - y0, y1 - wy));
			const float v = 1.f - SmoothStep(-soft, soft, sd);
			float& m = m_Mask[ch][(size_t)ty * m_MaskN + tx];
			m = std::max(m, v);
		}
	}
}

float World::Mask(int channel, float x, float y) const
{
	const int tx = std::min(m_MaskN - 1, std::max(0, (int)(x * MASK_RES)));
	const int ty = std::min(m_MaskN - 1, std::max(0, (int)(y * MASK_RES)));
	return m_Mask[channel][(size_t)ty * m_MaskN + tx];
}

// ---------------------------------------------------------------------------
// objects & collision
// ---------------------------------------------------------------------------
bool World::Free(float x, float y, float margin) const
{
	const int x0 = (int)std::floor(x - margin), x1 = (int)std::floor(x + margin);
	const int y0 = (int)std::floor(y - margin), y1 = (int)std::floor(y + margin);
	for (int ty = y0; ty <= y1; ++ty)
	{
		for (int tx = x0; tx <= x1; ++tx)
		{
			if (tx >= 0 && ty >= 0 && tx < m_Size && ty < m_Size && m_Occupied[(size_t)ty * m_Size + tx])
				return false;
		}
	}
	return Mask(0, x, y) < 0.2f && Mask(1, x, y) < 0.15f && Mask(2, x, y) < 0.15f && Mask(3, x, y) < 0.12f;
}

void World::Occupy(float x0, float y0, float x1, float y1)
{
	for (int ty = std::max(0, (int)std::floor(y0)); ty <= std::min(m_Size - 1, (int)std::floor(y1)); ++ty)
		for (int tx = std::max(0, (int)std::floor(x0)); tx <= std::min(m_Size - 1, (int)std::floor(x1)); ++tx)
			m_Occupied[(size_t)ty * m_Size + tx] = 1;
}

int World::Add(const Sprite* s, float x, float y)
{
	WorldObject o;
	o.sprite = s;
	o.x = x;
	o.y = y;
	m_Objects.push_back(o);
	return (int)m_Objects.size() - 1;
}

void World::Insert(int index)
{
	const WorldObject& o = m_Objects[index];
	const float ex = o.shape == Shape::Circle ? o.r : o.hx;
	const float ey = o.shape == Shape::Circle ? o.r : o.hy;
	const int x0 = std::max(0, (int)std::floor(o.x - ex)), x1 = std::min(m_Size - 1, (int)std::floor(o.x + ex));
	const int y0 = std::max(0, (int)std::floor(o.y - ey)), y1 = std::min(m_Size - 1, (int)std::floor(o.y + ey));
	for (int ty = y0; ty <= y1; ++ty)
		for (int tx = x0; tx <= x1; ++tx)
			m_Cells[(size_t)ty * m_Size + tx].push_back(index);
}

bool World::Blocked(float x, float y, float radius) const
{
	const float edge = 2.5f;
	if (x < edge || y < edge || x > m_Size - edge || y > m_Size - edge)
		return true;
	const float o = radius * 0.8f;
	// water blocks movement except on bridge tiles
	auto wet = [&](float px, float py) { return Mask(3, px, py) > 0.5f && !OnBridge(px, py); };
	if (wet(x, y) || wet(x + o, y) || wet(x - o, y) || wet(x, y + o) || wet(x, y - o))
		return true;

	const int x0 = std::max(0, (int)std::floor(x - radius)), x1 = std::min(m_Size - 1, (int)std::floor(x + radius));
	const int y0 = std::max(0, (int)std::floor(y - radius)), y1 = std::min(m_Size - 1, (int)std::floor(y + radius));
	for (int ty = y0; ty <= y1; ++ty)
	{
		for (int tx = x0; tx <= x1; ++tx)
		{
			for (int idx : m_Cells[(size_t)ty * m_Size + tx])
			{
				const WorldObject& ob = m_Objects[idx];
				if (ob.shape == Shape::Circle)
				{
					const float dx = x - ob.x, dy = y - ob.y;
					const float rr = radius + ob.r;
					if (dx * dx + dy * dy < rr * rr)
						return true;
				}
				else if (ob.shape == Shape::Box)
				{
					const float qx = std::min(std::max(x, ob.x - ob.hx), ob.x + ob.hx);
					const float qy = std::min(std::max(y, ob.y - ob.hy), ob.y + ob.hy);
					const float dx = x - qx, dy = y - qy;
					if (dx * dx + dy * dy < radius * radius)
						return true;
				}
			}
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// the village layout
// ---------------------------------------------------------------------------
void World::BuildVillage(Renderer* renderer, const Atlas& atlas, const std::vector<Vec2>& reserved)
{
	Reset(128);
	m_Objects.reserve(9000);

	std::mt19937 rng(20260910u);
	std::uniform_real_distribution<float> uni(0.f, 1.f);
	auto rnd = [&]() { return uni(rng); };

	// Roads all lead to the plaza: bus stop (west), farm (east), pond (south),
	// shop & north woods (north-east), residential lane (west), barn lane, forest trail.
	m_Roads = {
		{ { 18, 84 }, { 26, 79 }, { 34, 74 }, { 42, 69 }, { 50, 64.5f }, { 56.5f, 61.5f } },
		{ { 66, 59 }, { 72, 57.5f }, { 80, 56 }, { 88, 55.5f }, { 96, 55 }, { 104, 53 } },
		{ { 61, 65.5f }, { 61, 71 }, { 60.5f, 77 }, { 60.5f, 82 }, { 61, 86 } },
		{ { 64.5f, 56 }, { 68, 53.5f }, { 72, 52 }, { 76, 49 }, { 80, 43 }, { 84, 34 }, { 88, 26 }, { 90, 16 } },
		{ { 56, 58 }, { 50, 56.5f }, { 44, 56 }, { 38, 58 }, { 34, 63 } },
		{ { 92, 55.3f }, { 93, 51 }, { 94, 48.5f } },
		{ { 58, 55 }, { 54, 48 }, { 50, 40 }, { 46, 30 }, { 44, 20 } },
	};
	const float widths[] = { 2.4f, 2.2f, 2.0f, 2.0f, 1.8f, 1.6f, 1.5f };
	for (size_t i = 0; i < m_Roads.size(); ++i)
		PaintRoad(m_Roads[i], widths[i]);

	Paint(1, 61.f, 60.f, 5.5f, 0.35f);                      // cobblestone plaza
	PaintRect(2, 82.f, 57.5f, 91.f, 66.f, 0.25f);           // fields
	PaintRect(2, 93.f, 57.5f, 103.f, 66.f, 0.25f);
	PaintRect(2, 99.f, 45.5f, 107.f, 52.f, 0.25f);
	Paint(3, 50.f, 92.f, 6.f, 3.5f);                        // pond
	Paint(3, 45.f, 95.5f, 4.5f, 3.f);
	Paint(3, 54.5f, 96.5f, 4.f, 3.f);

	for (const Vec2& p : reserved)
		Occupy(p.x - 1.2f, p.y - 1.2f, p.x + 1.2f, p.y + 1.2f);

	auto prop = [&](const char* name, float x, float y, Shape shape, float a, float b, bool flat, bool flip) {
		const Sprite* s = atlas.Get(name);
		if (!s)
			return;
		const int idx = Add(s, x, y);
		WorldObject& o = m_Objects[idx];
		o.flat = flat;
		o.flip = flip;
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
		Occupy(x - 0.6f, y - 0.6f, x + 0.6f, y + 0.6f);
	};

	struct Placement { const char* name; float x0, y0; };
	const Placement buildings[] = {
		{ "village_hall", 58.f, 49.f }, { "shop", 70.f, 45.f }, { "barn", 92.f, 43.f }, { "pavilion", 56.5f, 83.5f },
		{ "house_red", 49.f, 50.f }, { "house_blue", 66.f, 61.f }, { "house_green", 52.f, 67.f }, { "house_orange", 64.f, 68.f },
		{ "house_red", 42.f, 59.5f }, { "house_green", 78.f, 59.f }, { "house_blue", 36.f, 65.f }, { "house_orange", 66.f, 40.f },
	};
	for (const Placement& b : buildings)
	{
		const Sprite* s = atlas.Get(b.name);
		if (!s)
			continue;
		const int idx = Add(s, b.x0 + s->fw * 0.5f, b.y0 + s->fd * 0.5f);
		WorldObject& o = m_Objects[idx];
		o.building = true;
		o.shape = Shape::Box;
		o.hx = s->fw * 0.5f;
		o.hy = s->fd * 0.5f;
		Insert(idx);
		Occupy(b.x0 - 1.f, b.y0 - 1.f, b.x0 + s->fw + 1.f, b.y0 + s->fd + 1.f);
		for (int ty = (int)b.y0; ty < (int)std::ceil(b.y0 + s->fd); ++ty)
			for (int tx = (int)b.x0; tx < (int)std::ceil(b.x0 + s->fw); ++tx)
				m_BuildingTiles[(size_t)ty * m_Size + tx] = 1;
	}

	// plaza & landmarks
	prop("well", 61.f, 60.f, Shape::Circle, 0.85f, 0.f, false, false);
	prop("bench", 57.5f, 63.6f, Shape::Box, 0.7f, 0.25f, false, false);
	prop("bench", 64.6f, 63.6f, Shape::Box, 0.7f, 0.25f, false, false);
	prop("sign_village", 20.4f, 79.8f, Shape::Circle, 0.18f, 0.f, false, false);
	prop("bus_sign", 18.8f, 81.2f, Shape::Circle, 0.18f, 0.f, false, false);
	prop("bench", 17.4f, 82.6f, Shape::Box, 0.7f, 0.25f, false, false);
	prop("sign_farm", 68.2f, 60.2f, Shape::Circle, 0.18f, 0.f, false, false);
	prop("sign_pond", 63.2f, 67.5f, Shape::Circle, 0.18f, 0.f, false, false);
	// shop front
	prop("crate_apple", 69.2f, 50.3f, Shape::Box, 0.35f, 0.35f, false, false);
	prop("crate_cabbage", 68.4f, 49.4f, Shape::Box, 0.35f, 0.35f, false, false);
	prop("barrel", 75.7f, 47.0f, Shape::Circle, 0.28f, 0.f, false, false);
	prop("crate_stack", 75.6f, 46.0f, Shape::Box, 0.35f, 0.35f, false, false);
	// farm
	prop("haystack", 90.4f, 45.5f, Shape::Circle, 0.6f, 0.f, false, false);
	prop("haystack", 98.3f, 43.6f, Shape::Circle, 0.6f, 0.f, false, false);
	prop("crate_stack", 96.0f, 48.3f, Shape::Box, 0.35f, 0.35f, false, false);
	prop("barrel", 91.3f, 48.0f, Shape::Circle, 0.28f, 0.f, false, false);
	prop("scarecrow", 97.5f, 61.5f, Shape::Circle, 0.25f, 0.f, false, false);

	auto fenceX = [&](float x0, float x1, float y) {
		for (float x = x0; x < x1 - 0.01f; x += 1.f)
			prop("fence_x", x + 0.5f, y, Shape::Box, 0.5f, 0.1f, false, false);
	};
	auto fenceY = [&](float x, float y0, float y1) {
		for (float y = y0; y < y1 - 0.01f; y += 1.f)
			prop("fence_y", x, y + 0.5f, Shape::Box, 0.1f, 0.5f, false, false);
	};
	fenceX(81.8f, 85.8f, 57.1f);
	fenceX(87.8f, 91.2f, 57.1f);
	fenceY(81.6f, 57.2f, 66.2f);
	fenceX(81.8f, 91.2f, 66.4f);
	fenceX(92.8f, 96.8f, 57.1f);
	fenceX(98.8f, 103.2f, 57.1f);
	fenceY(103.4f, 57.2f, 66.2f);
	fenceX(92.8f, 103.2f, 66.4f);

	auto crops = [&](float x0, float y0, float x1, float y1) {
		for (float y = y0 + 0.8f; y < y1 - 0.4f; y += 1.0f)
			for (float x = x0 + 0.6f; x < x1 - 0.4f; x += 0.85f)
			{
				const Sprite* s = atlas.Get("cabbage");
				const int idx = Add(s, x + (rnd() - 0.5f) * 0.12f, y);
				m_Objects[idx].flat = true;
			}
	};
	crops(82.f, 57.5f, 91.f, 66.f);
	crops(93.f, 57.5f, 103.f, 66.f);
	crops(99.f, 45.5f, 107.f, 52.f);

	// street lamps alternate sides along the main roads
	auto lampsAlong = [&](const std::vector<Vec2>& road, float spacing, float offset) {
		float carry = spacing * 0.5f;
		int side = 1;
		for (size_t i = 0; i + 1 < road.size(); ++i)
		{
			const float dx = road[i + 1].x - road[i].x, dy = road[i + 1].y - road[i].y;
			const float len = std::sqrt(dx * dx + dy * dy);
			float t = carry;
			while (t < len)
			{
				const float px = road[i].x + dx / len * t, py = road[i].y + dy / len * t;
				const float lx = px - dy / len * offset * side, ly = py + dx / len * offset * side;
				if (Free(lx, ly, 0.3f))
					prop("lamp", lx, ly, Shape::Circle, 0.18f, 0.f, false, false);
				side = -side;
				t += spacing;
			}
			carry = t - len;
		}
	};
	lampsAlong(m_Roads[0], 9.f, 1.9f);
	lampsAlong(m_Roads[1], 10.f, 1.8f);
	lampsAlong(m_Roads[2], 8.f, 1.7f);
	const float lampAngles[] = { 0.8f, 2.35f, 3.9f, 5.5f };
	for (float a : lampAngles)
	{
		const float lx = 61.f + std::cos(a) * 6.4f, ly = 60.f + std::sin(a) * 6.4f;
		if (Free(lx, ly, 0.2f))
			prop("lamp", lx, ly, Shape::Circle, 0.18f, 0.f, false, false);
	}

	// wooden gate at the end of the north-east forest trail: the way to the hunting field
	prop("gate_mountain", 89.4f, 18.4f, Shape::None, 0.f, 0.f, false, false);
	Occupy(86.5f, 14.f, 92.5f, 21.5f);

	// blossom trees framing the pavilion and the shop
	const Vec2 blossoms[] = { { 54.2f, 82.4f }, { 63.2f, 84.0f }, { 57.4f, 89.6f }, { 68.2f, 46.6f } };
	for (const Vec2& p : blossoms)
	{
		const int idx = Add(atlas.Get("tree_blossom"), p.x, p.y);
		m_Objects[idx].shape = Shape::Circle;
		m_Objects[idx].r = 0.38f;
		Insert(idx);
		Occupy(p.x - 0.6f, p.y - 0.6f, p.x + 0.6f, p.y + 0.6f);
		m_TreeTiles[(size_t)(int)p.y * m_Size + (int)p.x] = 1;
	}

	const char* broadleaf[] = { "tree_a", "tree_b", "tree_c" };
	const char* pines[] = { "tree_pine", "tree_pine2" };
	auto tree = [&](float x, float y, float pineChance) {
		if (x > 50.f && x < 70.f && y > 78.f && y < 95.f)
			return; // keep the pavilion and its approach open
		const bool inside = x > 0.f && y > 0.f && x < m_Size && y < m_Size;
		if (inside && !Free(x, y, 0.5f))
			return;
		const bool pine = rnd() < pineChance;
		const Sprite* s = atlas.Get(pine ? pines[(int)(rnd() * 2) % 2] : broadleaf[(int)(rnd() * 3) % 3]);
		const int idx = Add(s, x, y);
		if (inside)
		{
			m_Objects[idx].shape = Shape::Circle;
			m_Objects[idx].r = 0.38f;
			Insert(idx);
			Occupy(x - 0.5f, y - 0.5f, x + 0.5f, y + 0.5f);
			m_Objects[idx].sway = 1.2f;
			m_TreeTiles[(size_t)(int)y * m_Size + (int)x] = 1;
		}
	};

	// dense forest ring, continuing a little past the map edge so the border never looks empty
	for (int ty = -8; ty < m_Size + 8; ++ty)
	{
		for (int tx = -8; tx < m_Size + 8; ++tx)
		{
			const int d = std::min(std::min(tx, ty), std::min(m_Size - 1 - tx, m_Size - 1 - ty));
			if (d >= 12)
				continue;
			const float p = d < 0 ? 0.5f : 0.55f - d * 0.037f;
			if (rnd() < p)
				tree(tx + rnd(), ty + rnd(), (tx + ty) < m_Size ? 0.55f : 0.2f);
		}
	}
	struct Grove { float x0, y0, x1, y1, density, pine; };
	const Grove groves[] = {
		{ 28, 8, 100, 34, 0.30f, 0.5f },   // north woods
		{ 104, 38, 118, 82, 0.25f, 0.2f }, // east of the farm
		{ 14, 88, 40, 118, 0.12f, 0.15f }, // south-west meadow
		{ 62, 76, 110, 116, 0.07f, 0.1f }, // south meadow
		{ 34, 38, 86, 82, 0.035f, 0.1f },  // shade trees inside the village
	};
	for (const Grove& g : groves)
		for (int ty = (int)g.y0; ty < (int)g.y1; ++ty)
			for (int tx = (int)g.x0; tx < (int)g.x1; ++tx)
				if (rnd() < g.density)
					tree(tx + rnd(), ty + rnd(), g.pine);

	// pond edge: reeds on the shore, lily pads in the deep water
	for (int i = 0; i < 260; ++i)
	{
		const float a = rnd() * 6.2832f;
		const float r = 4.f + rnd() * 5.f;
		const float x = 50.f + std::cos(a) * r * 1.2f, y = 94.f + std::sin(a) * r;
		const float w = Mask(3, x, y);
		if (w > 0.28f && w < 0.46f && rnd() < 0.35f)
		{
			prop("reeds", x, y, Shape::None, 0.f, 0.f, false, rnd() < 0.5f);
			m_Objects.back().sway = 3.f;
		}
		else if (w > 0.8f && rnd() < 0.12f)
			prop(rnd() < 0.3f ? "lily_flower" : "lily", x, y, Shape::None, 0.f, 0.f, true, rnd() < 0.5f);
	}

	// ground cover
	const char* flowers[] = { "flowers_a", "flowers_b", "flowers_c" };
	const char* tufts[] = { "grass_tuft", "grass_tuft2" };
	for (int i = 0; i < 900; ++i)
	{
		const float x = 5.f + rnd() * (m_Size - 10), y = 5.f + rnd() * (m_Size - 10);
		if (Free(x, y, 0.1f))
		{
			prop(tufts[(int)(rnd() * 2) % 2], x, y, Shape::None, 0.f, 0.f, true, rnd() < 0.5f);
			m_Objects.back().sway = 2.5f;
		}
	}
	for (int i = 0; i < 700; ++i)
	{
		const bool meadow = i < 220;
		const float x = meadow ? 64.f + rnd() * 40.f : 5.f + rnd() * (m_Size - 10);
		const float y = meadow ? 78.f + rnd() * 36.f : 5.f + rnd() * (m_Size - 10);
		if (Free(x, y, 0.1f))
		{
			prop(flowers[(int)(rnd() * 3) % 3], x, y, Shape::None, 0.f, 0.f, true, rnd() < 0.5f);
			m_Objects.back().sway = 1.5f;
		}
	}
	const char* bushes[] = { "bush", "bush_flower", "bush_flower2", "bush" };
	for (int i = 0; i < 160; ++i)
	{
		const float x = 5.f + rnd() * (m_Size - 10), y = 5.f + rnd() * (m_Size - 10);
		if (Free(x, y, 0.4f))
			prop(bushes[(int)(rnd() * 4) % 4], x, y, Shape::Circle, 0.35f, 0.f, false, false);
	}
	for (int i = 0; i < 70; ++i)
	{
		const float x = 5.f + rnd() * (m_Size - 10), y = 5.f + rnd() * (m_Size - 10);
		if (Free(x, y, 0.4f))
			prop(rnd() < 0.5f ? "rock_a" : "rock_b", x, y, Shape::Circle, 0.32f, 0.f, false, false);
	}

	BuildTextures(renderer);
}

void World::BuildTextures(Renderer* renderer)
{
	UploadMask(renderer);

	std::vector<unsigned char> mp((size_t)m_Size * m_Size * 4);
	for (int ty = 0; ty < m_Size; ++ty)
	{
		for (int tx = 0; tx < m_Size; ++tx)
		{
			const float cx = tx + 0.5f, cy = ty + 0.5f;
			const size_t i = (size_t)ty * m_Size + tx;
			int r = 104, g = 156, b = 82;
			if (m_TreeTiles[i]) { r = 64; g = 114; b = 72; }
			const float water = Mask(3, cx, cy);
			if (water > 0.3f) { r = 222; g = 206; b = 162; }
			if (water > 0.5f) { r = 86; g = 152; b = 194; }
			if (Mask(2, cx, cy) > 0.5f) { r = 152; g = 110; b = 76; }
			if (Mask(0, cx, cy) > 0.5f) { r = 206; g = 172; b = 120; }
			if (Mask(1, cx, cy) > 0.5f) { r = 200; g = 194; b = 180; }
			if (m_BuildingTiles[i]) { r = 186; g = 98; b = 82; }
			const int d = std::min(std::min(tx, ty), std::min(m_Size - 1 - tx, m_Size - 1 - ty));
			const float shade = d < 10 ? 0.72f + 0.028f * d : 1.f;
			mp[i * 4 + 0] = (unsigned char)(r * shade);
			mp[i * 4 + 1] = (unsigned char)(g * shade);
			mp[i * 4 + 2] = (unsigned char)(b * shade);
			mp[i * 4 + 3] = 255;
		}
	}
	renderer->DeleteTexture(m_MiniTex);
	m_MiniTex = renderer->CreateTexture(m_Size, m_Size, mp.data(), false, true);
}
