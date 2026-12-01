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
	m_NavMask.assign((size_t)size * size, 0);
	m_Distance.assign((size_t)size * size, 0);
	m_Cells.assign((size_t)size * size, std::vector<int>());
	m_Objects.clear();
	m_Roads.clear();
	m_Chunks.clear();
	m_ChunkN = 0;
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

bool World::NavWalkable(int tx, int ty) const
{
	if (tx < 0 || ty < 0 || tx >= m_Size || ty >= m_Size)
		return false;
	return (m_NavMask[(size_t)ty * m_Size + tx] & 1) != 0;
}

bool World::NavCanStep(int tx, int ty, int dx, int dy) const
{
	const int nx = tx + dx, ny = ty + dy;
	if (tx < 0 || ty < 0 || tx >= m_Size || ty >= m_Size ||
		nx < 0 || ny < 0 || nx >= m_Size || ny >= m_Size)
		return false;
	if (dx == 0 && dy == 0)
		return (m_NavMask[(size_t)ty * m_Size + tx] & 1) != 0;
	if (dx != 0 && dy == 0)
	{
		const int mx = dx > 0 ? tx : tx - 1;
		return (m_NavMask[(size_t)ty * m_Size + mx] & 2) != 0;
	}
	if (dx == 0 && dy != 0)
	{
		const int my = dy > 0 ? ty : ty - 1;
		return (m_NavMask[(size_t)my * m_Size + tx] & 4) != 0;
	}
	// Diagonal: require all 4 edges around the shared corner and the corner itself to be clear.
	const int cx = dx > 0 ? tx : tx - 1;
	const int cy = dy > 0 ? ty : ty - 1;
	return (m_NavMask[(size_t)ty * m_Size + cx] & 2) != 0 &&
		(m_NavMask[(size_t)cy * m_Size + tx] & 4) != 0 &&
		(m_NavMask[(size_t)ny * m_Size + cx] & 2) != 0 &&
		(m_NavMask[(size_t)cy * m_Size + nx] & 4) != 0 &&
		(m_NavMask[(size_t)cy * m_Size + cx] & 8) != 0;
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
// drawing chunks
// ---------------------------------------------------------------------------
void World::BuildChunks()
{
	m_ChunkN = (m_Size + CHUNK - 1) / CHUNK;
	m_Chunks.assign((size_t)m_ChunkN * m_ChunkN, std::vector<int>());
	for (size_t i = 0; i < m_Objects.size(); ++i)
	{
		// decoration just past the map edge goes into the border chunks
		const int cx = std::min(m_ChunkN - 1, std::max(0, (int)std::floor(m_Objects[i].x / CHUNK)));
		const int cy = std::min(m_ChunkN - 1, std::max(0, (int)std::floor(m_Objects[i].y / CHUNK)));
		m_Chunks[(size_t)cy * m_ChunkN + cx].push_back((int)i);
	}
}

void World::BuildNavGrid()
{
	const int S = m_Size;
	const float r = 0.3f;
	m_NavMask.assign((size_t)S * S, 0);
	for (int ty = 0; ty < S; ++ty)
	{
		for (int tx = 0; tx < S; ++tx)
		{
			if (!Blocked(tx + 0.5f, ty + 0.5f, r))
				m_NavMask[(size_t)ty * S + tx] |= 1;
		}
	}
	for (int ty = 0; ty < S; ++ty)
	{
		for (int tx = 0; tx < S; ++tx)
		{
			const size_t t = (size_t)ty * S + tx;
			if (!(m_NavMask[t] & 1))
				continue;
			if (tx + 1 < S && (m_NavMask[t + 1] & 1) && !Blocked(tx + 1.0f, ty + 0.5f, r))
				m_NavMask[t] |= 2;
			if (ty + 1 < S && (m_NavMask[t + S] & 1) && !Blocked(tx + 0.5f, ty + 1.0f, r))
				m_NavMask[t] |= 4;
			if (tx + 1 < S && ty + 1 < S && !Blocked(tx + 1.0f, ty + 1.0f, r))
				m_NavMask[t] |= 8;
		}
	}
}
