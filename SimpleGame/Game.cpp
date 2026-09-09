#include "stdafx.h"
#include "Game.h"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "Renderer.h"

namespace
{
	// Isometric tile spacing (distance between neighboring tile centers on screen).
	const float TILE_HALF_WIDTH = 30.f;
	const float TILE_HALF_HEIGHT = 15.f;

	// Ground tile visual size (kept a bit smaller than the spacing above to leave grid gaps).
	const float TILE_DRAW_W = 24.f;
	const float TILE_DRAW_H = 12.f;

	// Every "important" shape (characters, landmark, quest marker, trees) gets a dark
	// outline drawn slightly larger underneath it -- a cheap flat/cel-shaded look that
	// reads much better than plain solid rects, without needing any texture pipeline.
	const float OUTLINE_THICKNESS = 3.f;
	const float OUTLINE_R = 0.10f, OUTLINE_G = 0.09f, OUTLINE_B = 0.12f;

	// Character sprite parts: shadow + torso + head, stacked as a small standing
	// silhouette. Combined with the outline above this is what actually reads as
	// "a person" instead of a colored bar.
	const float SHADOW_W = 18.f;
	const float SHADOW_H = 8.f;
	const float BODY_W = 14.f;
	const float BODY_H = 18.f;
	const float BODY_Y_OFFSET = 16.f;
	const float HEAD_SIZE = 10.f;
	const float HEAD_Y_OFFSET = 30.f;
	const float SKIN_R = 0.94f, SKIN_G = 0.80f, SKIN_B = 0.68f;
	const float MARKER_SIZE = 7.f;
	const float MARKER_Y_OFFSET = 48.f;
	const float BOB_AMPLITUDE = 1.6f;
	const float BOB_SPEED = 3.0f;

	const float PLAYER_SPEED = 3.0f; // tiles per second
	const float INTERACT_RADIUS = 0.75f;

	// A far-negative depth so sky bands always draw first, regardless of world depth.
	const float SKY_DEPTH = -1000.f;
}

Game::Game()
{
	m_PlayerPos.x = 0.f;
	m_PlayerPos.y = 0.f;

	// Keep the village centered in the window regardless of world size.
	const float center = (WORLD_SIZE - 1) * 0.5f;
	const float centerScreenX = (center - center) * TILE_HALF_WIDTH;
	const float centerScreenY = -(center + center) * TILE_HALF_HEIGHT;
	m_CameraOffsetX = -centerScreenX;
	m_CameraOffsetY = -centerScreenY;

	SetupVillage();
}

void Game::SetupVillage()
{
	// Elder: landmark NPC standing by the village well, no interaction needed.
	m_Villagers.push_back({ { 4.f, 3.f }, 0.75f, 0.75f, 0.80f, false, false });

	// Quest targets: greet all three (SPACE nearby) to finish the tutorial.
	m_Villagers.push_back({ { 1.f, 5.f }, 0.70f, 0.30f, 0.45f, true, false });
	m_Villagers.push_back({ { 6.f, 2.f }, 0.35f, 0.45f, 0.70f, true, false });
	m_Villagers.push_back({ { 6.f, 6.f }, 0.75f, 0.55f, 0.25f, true, false });

	// Decorative villagers: just fill out the village, no interaction.
	m_Villagers.push_back({ { 2.f, 2.f }, 0.45f, 0.45f, 0.55f, false, false });
	m_Villagers.push_back({ { 5.f, 6.f }, 0.50f, 0.55f, 0.40f, false, false });

	// Static props for visual variety; kept off the road/plaza and away from villagers.
	m_TreePositions.push_back({ 0.f, 2.f });
	m_TreePositions.push_back({ 2.f, 0.f });
	m_TreePositions.push_back({ 7.f, 3.f });
	m_TreePositions.push_back({ 5.f, 7.f });
	m_BushPositions.push_back({ 1.f, 3.f });
	m_BushPositions.push_back({ 6.f, 5.f });
}

void Game::OnKeyDown(unsigned char key)
{
	switch (key)
	{
	case 'w': case 'W': m_MoveUp = true; break;
	case 's': case 'S': m_MoveDown = true; break;
	case 'a': case 'A': m_MoveLeft = true; break;
	case 'd': case 'D': m_MoveRight = true; break;
	case ' ': TryInteract(); break;
	default: break;
	}
}

void Game::OnKeyUp(unsigned char key)
{
	switch (key)
	{
	case 'w': case 'W': m_MoveUp = false; break;
	case 's': case 'S': m_MoveDown = false; break;
	case 'a': case 'A': m_MoveLeft = false; break;
	case 'd': case 'D': m_MoveRight = false; break;
	default: break;
	}
}

void Game::Update(float dt)
{
	m_TimeSeconds += dt;

	float moveX = 0.f, moveY = 0.f;
	if (m_MoveUp)    moveY -= 1.f;
	if (m_MoveDown)  moveY += 1.f;
	if (m_MoveLeft)  moveX -= 1.f;
	if (m_MoveRight) moveX += 1.f;

	if (moveX != 0.f && moveY != 0.f)
	{
		// Normalize diagonal movement so it isn't faster than cardinal movement.
		moveX *= 0.70710678f;
		moveY *= 0.70710678f;
	}

	m_PlayerPos.x += moveX * PLAYER_SPEED * dt;
	m_PlayerPos.y += moveY * PLAYER_SPEED * dt;

	const float maxCoord = (float)(WORLD_SIZE - 1);
	if (m_PlayerPos.x < 0.f) m_PlayerPos.x = 0.f;
	if (m_PlayerPos.x > maxCoord) m_PlayerPos.x = maxCoord;
	if (m_PlayerPos.y < 0.f) m_PlayerPos.y = 0.f;
	if (m_PlayerPos.y > maxCoord) m_PlayerPos.y = maxCoord;
}

void Game::TryInteract()
{
	if (m_QuestComplete)
		return;

	for (Villager& v : m_Villagers)
	{
		if (!v.isQuestTarget || v.greeted)
			continue;

		const float dx = v.pos.x - m_PlayerPos.x;
		const float dy = v.pos.y - m_PlayerPos.y;
		if (dx * dx + dy * dy <= INTERACT_RADIUS * INTERACT_RADIUS)
		{
			v.greeted = true;
			++m_GreetedCount;
			std::cout << "마을 사람과 인사했습니다! (" << m_GreetedCount << "/3)\n";

			if (m_GreetedCount >= 3)
			{
				m_QuestComplete = true;
				std::cout << "튜토리얼 완료! 마을 사람들과 모두 인사를 나눴습니다.\n";
			}
			return;
		}
	}

	std::cout << "근처에 인사할 마을 사람이 없습니다.\n";
}

void Game::GetTileColor(int x, int y, float& r, float& g, float& b) const
{
	if (x == 4 && y == 4)
	{
		r = 0.30f; g = 0.55f; b = 0.75f; // village well (landmark)
		return;
	}
	if (x == 4 || y == 4)
	{
		r = 0.55f; g = 0.40f; b = 0.20f; // dirt road crossing the village
		return;
	}
	if ((x + y) % 2 == 0)
	{
		r = 0.24f; g = 0.58f; b = 0.28f; // grass, shade A
	}
	else
	{
		r = 0.19f; g = 0.50f; b = 0.23f; // grass, shade B
	}
}

void Game::ProjectToScreen(float worldX, float worldY, float& screenX, float& screenY) const
{
	// Classic 2:1 dimetric ("quarter view") projection.
	screenX = (worldX - worldY) * TILE_HALF_WIDTH + m_CameraOffsetX;
	screenY = -(worldX + worldY) * TILE_HALF_HEIGHT + m_CameraOffsetY;
}

void Game::PushRect(std::vector<DrawItem>& items, float depthKey, float screenX, float screenY,
	float sizeX, float sizeY, float r, float g, float b, float a) const
{
	items.push_back({ depthKey, screenX, screenY, sizeX, sizeY, r, g, b, a });
}

void Game::PushOutlinedRect(std::vector<DrawItem>& items, float depthKey, float screenX, float screenY,
	float sizeX, float sizeY, float r, float g, float b, float a) const
{
	// Outline first, fill second, same depth: std::stable_sort keeps this insertion
	// order for equal keys, so the fill always paints on top of its own outline.
	PushRect(items, depthKey, screenX, screenY, sizeX + OUTLINE_THICKNESS, sizeY + OUTLINE_THICKNESS,
		OUTLINE_R, OUTLINE_G, OUTLINE_B, a);
	PushRect(items, depthKey, screenX, screenY, sizeX, sizeY, r, g, b, a);
}

void Game::AddSkyDraws(std::vector<DrawItem>& items) const
{
	// A soft dusk-over-the-village gradient, drawn as a handful of overlapping bands
	// in screen space (not projected through the world), always behind everything else.
	// Centers are spaced 88px apart with a 94px height each (6px overlap) so the six
	// bands cover the whole 500px-tall window with margin to spare -- no seams.
	struct Band { float y, r, g, b; };
	static const Band bands[] =
	{
		{  220.f, 0.55f, 0.74f, 0.88f },
		{  132.f, 0.64f, 0.78f, 0.84f },
		{   44.f, 0.78f, 0.80f, 0.74f },
		{  -44.f, 0.90f, 0.80f, 0.62f },
		{ -132.f, 0.85f, 0.70f, 0.53f },
		{ -220.f, 0.72f, 0.58f, 0.46f },
	};
	const float BAND_HEIGHT = 94.f;

	for (const Band& band : bands)
	{
		PushRect(items, SKY_DEPTH, 0.f, band.y, 520.f, BAND_HEIGHT, band.r, band.g, band.b, 1.f);
	}
}

void Game::AddCharacterDraws(std::vector<DrawItem>& items, float worldX, float worldY,
	float outfitR, float outfitG, float outfitB, bool showQuestMarker) const
{
	float sx, sy;
	ProjectToScreen(worldX, worldY, sx, sy);
	const float baseKey = worldX + worldY;

	// Phase offset per-position so characters don't all bob in lockstep.
	const float phase = worldX * 2.7f + worldY * 1.3f;
	const float bob = sinf(m_TimeSeconds * BOB_SPEED + phase) * BOB_AMPLITUDE;

	PushRect(items, baseKey, sx, sy, SHADOW_W, SHADOW_H, 0.05f, 0.05f, 0.05f, 0.35f);
	PushOutlinedRect(items, baseKey, sx, sy + BODY_Y_OFFSET + bob, BODY_W, BODY_H, outfitR, outfitG, outfitB, 1.f);
	PushOutlinedRect(items, baseKey, sx, sy + HEAD_Y_OFFSET + bob, HEAD_SIZE, HEAD_SIZE, SKIN_R, SKIN_G, SKIN_B, 1.f);

	if (showQuestMarker)
	{
		PushOutlinedRect(items, baseKey, sx, sy + MARKER_Y_OFFSET, MARKER_SIZE, MARKER_SIZE, 1.0f, 0.9f, 0.1f, 1.f);
	}
}

void Game::AddTreeDraws(std::vector<DrawItem>& items, float worldX, float worldY) const
{
	float sx, sy;
	ProjectToScreen(worldX, worldY, sx, sy);
	const float baseKey = worldX + worldY;

	PushRect(items, baseKey, sx, sy, 16.f, 7.f, 0.05f, 0.05f, 0.05f, 0.30f); // shadow
	PushOutlinedRect(items, baseKey, sx, sy + 10.f, 7.f, 16.f, 0.40f, 0.28f, 0.16f, 1.f); // trunk
	PushOutlinedRect(items, baseKey, sx, sy + 26.f, 24.f, 20.f, 0.16f, 0.42f, 0.20f, 1.f); // canopy (back)
	PushOutlinedRect(items, baseKey, sx, sy + 34.f, 18.f, 16.f, 0.22f, 0.52f, 0.24f, 1.f); // canopy (front, lighter)
}

void Game::AddBushDraws(std::vector<DrawItem>& items, float worldX, float worldY) const
{
	float sx, sy;
	ProjectToScreen(worldX, worldY, sx, sy);
	const float baseKey = worldX + worldY;

	PushRect(items, baseKey, sx, sy, 14.f, 6.f, 0.05f, 0.05f, 0.05f, 0.25f); // shadow
	PushOutlinedRect(items, baseKey, sx, sy + 8.f, 18.f, 12.f, 0.20f, 0.48f, 0.22f, 1.f);
}

void Game::Render(Renderer* renderer) const
{
	std::vector<DrawItem> items;
	items.reserve(6 + WORLD_SIZE * WORLD_SIZE + m_Villagers.size() * 4
		+ m_TreePositions.size() * 4 + m_BushPositions.size() * 2 + 2);

	AddSkyDraws(items);

	for (int y = 0; y < WORLD_SIZE; ++y)
	{
		for (int x = 0; x < WORLD_SIZE; ++x)
		{
			float sx, sy;
			ProjectToScreen((float)x, (float)y, sx, sy);
			float r, g, b;
			GetTileColor(x, y, r, g, b);

			const float depthKey = (float)(x + y);
			if (x == 4 && y == 4)
			{
				// Give the well a little presence with an outline; plain ground stays flat.
				PushOutlinedRect(items, depthKey, sx, sy, TILE_DRAW_W, TILE_DRAW_H, r, g, b, 1.f);
			}
			else
			{
				PushRect(items, depthKey, sx, sy, TILE_DRAW_W, TILE_DRAW_H, r, g, b, 1.f);
			}
		}
	}

	for (const Vec2& pos : m_TreePositions)
	{
		AddTreeDraws(items, pos.x, pos.y);
	}
	for (const Vec2& pos : m_BushPositions)
	{
		AddBushDraws(items, pos.x, pos.y);
	}

	for (const Villager& v : m_Villagers)
	{
		const bool marker = v.isQuestTarget && !v.greeted;
		float r = v.r, g = v.g, b = v.b;
		if (v.isQuestTarget && v.greeted)
		{
			r = 0.95f; g = 0.65f; b = 0.35f; // warm color once greeted/befriended
		}
		AddCharacterDraws(items, v.pos.x, v.pos.y, r, g, b, marker);
	}

	AddCharacterDraws(items, m_PlayerPos.x, m_PlayerPos.y, 0.95f, 0.85f, 0.25f, false);

	// Painter's algorithm: back-to-front by world depth so nearer objects draw on top.
	// stable_sort so equal-depth outline/fill pairs keep their push order.
	std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b)
	{
		return a.sortKey < b.sortKey;
	});

	for (const DrawItem& item : items)
	{
		renderer->DrawSolidRect(item.screenX, item.screenY, 0.f, item.sizeX, item.sizeY,
			item.r, item.g, item.b, item.a);
	}
}
