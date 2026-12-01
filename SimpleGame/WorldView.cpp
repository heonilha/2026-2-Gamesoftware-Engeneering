#include "stdafx.h"
#include "WorldView.h"

#include <algorithm>
#include <cmath>

namespace
{
	const char* VIEW_NAMES[3] = { "down", "up", "side" };
}

void CharacterSprites::Load(const Atlas& atlas, const std::string& id, bool withAttack)
{
	for (int v = 0; v < 3; ++v)
	{
		const std::string base = id + "_" + VIEW_NAMES[v];
		for (int k = 0; k < IDLE; ++k)
			idle[v][k] = atlas.Get(base + "_idle_" + std::to_string(k));
		for (int k = 0; k < WALK; ++k)
			walk[v][k] = atlas.Get(base + "_walk_" + std::to_string(k));
		if (withAttack)
			for (int k = 0; k < ATTACK; ++k)
				attack[v][k] = atlas.Get(id + "_attack_" + VIEW_NAMES[v] + "_" + std::to_string(k));
	}
}

const Sprite* CharacterSprites::Pick(Facing f, bool moving, float walkT, float idleT) const
{
	const int v = WorldView::ViewIndex(f);
	if (moving)
		return walk[v][((int)(walkT * WALK_FPS)) % WALK];
	return idle[v][((int)(std::max(0.f, idleT) * IDLE_FPS)) % IDLE];
}

const Sprite* CharacterSprites::Attack(Facing f, float progress) const
{
	const int k = std::min(ATTACK - 1, std::max(0, (int)(progress * ATTACK)));
	return attack[WorldView::ViewIndex(f)][k];
}

namespace WorldView
{
	void ToScreen(const Renderer* r, const Camera& c, float wx, float wy, float& sx, float& sy)
	{
		sx = (wx - wy) * HW - std::round(c.x) + r->Width() * 0.5f + std::round(c.shakeX);
		sy = (wx + wy) * HH - std::round(c.y) + r->Height() * 0.5f + std::round(c.shakeY);
	}

	void ScreenDeltaToWorld(float dx, float dy, float& wx, float& wy)
	{
		wx = (dx / HW + dy / HH) * 0.5f;
		wy = (dy / HH - dx / HW) * 0.5f;
	}

	void WorldDeltaToScreen(float wx, float wy, float& dx, float& dy)
	{
		dx = (wx - wy) * HW;
		dy = (wx + wy) * HH;
	}

	Facing FacingFromScreen(float sx, float sy)
	{
		if (std::fabs(sx) > std::fabs(sy))
			return sx < 0.f ? Facing::Left : Facing::Right;
		return sy < 0.f ? Facing::Up : Facing::Down;
	}

	int ViewIndex(Facing f)
	{
		return f == Facing::Down ? 0 : (f == Facing::Up ? 1 : 2);
	}

	void Follow(Camera& c, float wx, float wy, float dt, bool snap, float lift)
	{
		const float tx = (wx - wy) * HW;
		const float ty = (wx + wy) * HH - lift;
		if (snap)
		{
			c.x = tx;
			c.y = ty;
			return;
		}
		const float k = 1.f - std::exp(-dt * 5.f);
		c.x += (tx - c.x) * k;
		c.y += (ty - c.y) * k;
	}

	void DrawGround(GameContext& ctx, const World& w, const Camera& c, const Texture& layerB, float layerBScale)
	{
		GroundParams gp;
		gp.camX = std::round(c.x) - std::round(c.shakeX);
		gp.camY = std::round(c.y) - std::round(c.shakeY);
		gp.worldSize = (float)w.Size();
		gp.time = ctx.time;
		gp.mask = w.MaskTexture();
		gp.grass = ctx.grass;
		gp.dirt = ctx.dirt;
		gp.stone = ctx.stone;
		gp.layerB = layerB;
		gp.layerBScale = layerBScale;
		gp.sand = ctx.sand;
		gp.noise = ctx.noise;
		ctx.r->DrawGround(gp);
	}

	namespace
	{
		// Painter's-order fix for characters next to multi-tile buildings: plain x+y
		// sorting misplaces a character standing beside a long wall.
		bool InFrontOfBox(float px, float py, const WorldObject& o)
		{
			const float x0 = o.x - o.hx, x1 = o.x + o.hx, y0 = o.y - o.hy, y1 = o.y + o.hy;
			if (px >= x1 - 0.05f && py >= y0 - 0.3f)
				return true;
			return py >= y1 - 0.05f && px >= x0 - 0.3f;
		}
	}

	void DrawWorld(GameContext& ctx, const World& world, const Camera& cam, std::vector<Actor>& actors, const Color& tint,
		const std::function<void()>& afterDecals)
	{
		struct Item { float key; int kind; int index; float sx, sy; };
		Renderer* r = ctx.r;
		const float W = (float)r->Width(), H = (float)r->Height();
		const std::vector<WorldObject>& objs = world.Objects();
		std::vector<Item> items;
		items.reserve(800);

		auto fxFor = [&](const WorldObject& o, SpriteFx& fx) -> const SpriteFx* {
			if (o.sway <= 0.f)
				return nullptr;
			fx.sway = o.sway;
			fx.swayPhase = o.x * 0.9f + o.y * 1.7f;
			return &fx;
		};

		// Only the chunks that can reach the screen: invert the projection at the screen corners,
		// generously below the bottom edge since tall sprites (houses, trees) grow upward from their anchor.
		std::vector<int> visible;
		const int cn = world.ChunksPerSide();
		if (cn > 0)
		{
			float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
			const float cxs[2] = { -220.f, W + 220.f }, cys[2] = { -120.f, H + 460.f };
			for (float sx : cxs)
				for (float sy : cys)
				{
					const float a = (sx + std::round(cam.x) - W * 0.5f) / HW;   // x - y
					const float b = (sy + std::round(cam.y) - H * 0.5f) / HH;   // x + y
					const float wx = (a + b) * 0.5f, wy = (b - a) * 0.5f;
					x0 = std::min(x0, wx);
					x1 = std::max(x1, wx);
					y0 = std::min(y0, wy);
					y1 = std::max(y1, wy);
				}
			const int c0x = std::max(0, (int)std::floor(x0 / World::CHUNK)), c1x = std::min(cn - 1, (int)std::floor(x1 / World::CHUNK));
			const int c0y = std::max(0, (int)std::floor(y0 / World::CHUNK)), c1y = std::min(cn - 1, (int)std::floor(y1 / World::CHUNK));
			for (int cy = c0y; cy <= c1y; ++cy)
				for (int cx = c0x; cx <= c1x; ++cx)
				{
					const std::vector<int>& ch = world.Chunk(cx, cy);
					visible.insert(visible.end(), ch.begin(), ch.end());
				}
		}
		else
		{
			visible.resize(objs.size());
			for (size_t i = 0; i < objs.size(); ++i)
				visible[i] = (int)i;
		}

		std::vector<Item> buildings;
		for (int i : visible)
		{
			const WorldObject& o = objs[i];
			if (!o.sprite)
				continue;
			float sx, sy;
			ToScreen(r, cam, o.x, o.y, sx, sy);
			const float left = sx - o.sprite->ax, top = sy - o.sprite->ay;
			if (left > W + 8.f || top > H + 8.f || left + o.sprite->w < -8.f || top + o.sprite->h < -8.f)
				continue;
			if (o.flat)
			{
				SpriteFx fx;
				ctx.atlas.Draw(r, o.sprite, sx, sy, tint, o.flip, 1.f, fxFor(o, fx));
			}
			else
			{
				const Item it = { o.x + o.y, 0, (int)i, sx, sy };
				if (o.building)
					buildings.push_back(it);
				items.push_back(it);
			}
		}

		if (afterDecals)
			afterDecals();

		struct SeeRect { float l, t, r, b; bool drawn; };
		std::vector<SeeRect> seeRects;
		std::vector<int> seeSlot(actors.size(), -1);
		for (size_t i = 0; i < actors.size(); ++i)
		{
			const Actor& a = actors[i];
			float sx, sy;
			ToScreen(r, cam, a.wx, a.wy, sx, sy);
			if (sx < -160.f || sx > W + 160.f || sy < -40.f || sy > H + 260.f)
				continue;
			if (a.shadow)
				a.shadow(sx, sy);
			Item it = { a.wx + a.wy + a.depthBias, 1, (int)i, sx, sy };
			for (const Item& ob : buildings)
			{
				const WorldObject& b = objs[ob.index];
				const float bl = ob.sx - b.sprite->ax, bt = ob.sy - b.sprite->ay;
				if (sx + 30.f < bl || sx - 30.f > bl + b.sprite->w || sy < bt || sy - 110.f > bt + b.sprite->h)
					continue;
				const float bk = b.x + b.y;
				if (InFrontOfBox(a.wx, a.wy, b))
					it.key = std::max(it.key, bk + 0.001f);
				else
					it.key = std::min(it.key, bk - 0.001f);
			}
			if (a.seeThroughSource)
			{
				seeSlot[i] = (int)seeRects.size();
				seeRects.push_back({ sx - a.seeHalfWidth, sy - a.seeHeight, sx + a.seeHalfWidth, sy, false });
			}
			items.push_back(it);
		}

		std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key < b.key; });

		// Anything drawn in front of the player (or a nearby monster) that covers them turns see-through.
		for (const Item& it : items)
		{
			if (it.kind == 0)
			{
				const WorldObject& o = objs[it.index];
				Color c = tint;
				const float l = it.sx - o.sprite->ax, t = it.sy - o.sprite->ay;
				for (const SeeRect& sr : seeRects)
				{
					if (sr.drawn && l < sr.r && l + o.sprite->w > sr.l && t < sr.b && t + o.sprite->h > sr.t)
					{
						c.a = 0.32f;
						break;
					}
				}
				SpriteFx fx;
				ctx.atlas.Draw(r, o.sprite, it.sx, it.sy, c, o.flip, 1.f, fxFor(o, fx));
			}
			else
			{
				actors[it.index].draw(it.sx, it.sy);
				if (seeSlot[it.index] >= 0)
					seeRects[seeSlot[it.index]].drawn = true;
			}
		}
	}
}

void WorldView::DrawCampfireFlame(GameContext& ctx, float sx, float sy)
{
	const float t = ctx.time;
	const float flicker = 0.85f + 0.15f * std::sin(t * 13.f) * std::sin(t * 7.3f + 1.f);
	FxParams glow;
	glow.type = FxType::Glow;
	glow.cx = sx;
	glow.cy = sy;
	glow.rx = 150.f * flicker;
	glow.ry = 78.f * flicker;
	glow.color = Color(1.f, 0.62f, 0.25f, 0.42f);
	glow.color2 = Color(1.f, 0.45f, 0.15f, 1.f);
	ctx.r->DrawFx(glow);

	FxParams flame;
	flame.type = FxType::Flame;
	flame.cx = sx;
	flame.cy = sy - 26.f;
	flame.rx = 20.f;
	flame.ry = 32.f;
	flame.color = Color(1.f, 1.f, 1.f, 1.f);
	flame.additive = 0.35f;
	ctx.r->DrawFx(flame);

	for (int i = 0; i < 5; ++i)
	{
		const float phase = std::fmod(t * 0.7f + i * 0.21f, 1.f);
		const float ex = sx + std::sin(t * 2.3f + i * 1.7f) * 10.f * phase;
		const float ey = sy - 30.f - phase * 70.f;
		const float size = 2.2f * (1.f - phase);
		ctx.r->DrawSprite(ctx.dot, ex - size, ey - size, size * 2.f, size * 2.f, 0, 0, 1, 1,
			Color(1.f, 0.7f, 0.3f, (1.f - phase) * 0.9f));
	}
}
