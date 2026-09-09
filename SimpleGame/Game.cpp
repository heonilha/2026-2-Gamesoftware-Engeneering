#include "stdafx.h"
#include "Game.h"

#include <algorithm>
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

	// Character sprite parts: a flat shadow plus a taller "body" rect above it, which is
	// the classic cheap trick for reading flat 2D quads as standing 2.5D figures.
	const float SHADOW_W = 18.f;
	const float SHADOW_H = 8.f;
	const float BODY_W = 14.f;
	const float BODY_H = 22.f;
	const float BODY_Y_OFFSET = 20.f;
	const float MARKER_SIZE = 7.f;
	const float MARKER_Y_OFFSET = 45.f;

	const float PLAYER_SPEED = 3.0f; // tiles per second
	const float INTERACT_RADIUS = 0.75f;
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
	m_Villagers.push_back({ { 1.f, 5.f }, 0.65f, 0.35f, 0.55f, true, false });
	m_Villagers.push_back({ { 6.f, 2.f }, 0.65f, 0.35f, 0.55f, true, false });
	m_Villagers.push_back({ { 6.f, 6.f }, 0.65f, 0.35f, 0.55f, true, false });

	// Decorative villagers: just fill out the village, no interaction.
	m_Villagers.push_back({ { 2.f, 2.f }, 0.45f, 0.45f, 0.55f, false, false });
	m_Villagers.push_back({ { 5.f, 6.f }, 0.45f, 0.45f, 0.55f, false, false });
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
		r = 0.20f; g = 0.55f; b = 0.25f; // grass, shade A
	}
	else
	{
		r = 0.16f; g = 0.48f; b = 0.20f; // grass, shade B
	}
}

void Game::ProjectToScreen(float worldX, float worldY, float& screenX, float& screenY) const
{
	// Classic 2:1 dimetric ("quarter view") projection.
	screenX = (worldX - worldY) * TILE_HALF_WIDTH + m_CameraOffsetX;
	screenY = -(worldX + worldY) * TILE_HALF_HEIGHT + m_CameraOffsetY;
}

void Game::AddCharacterDraws(std::vector<DrawItem>& items, float worldX, float worldY,
	float bodyR, float bodyG, float bodyB, bool showQuestMarker) const
{
	float sx, sy;
	ProjectToScreen(worldX, worldY, sx, sy);
	const float baseKey = worldX + worldY;

	// Small offsets on the sort key keep shadow/body/marker layered correctly
	// relative to each other without disturbing depth order against other tiles.
	items.push_back({ baseKey + 0.1f, sx, sy, SHADOW_W, SHADOW_H, 0.05f, 0.05f, 0.05f, 0.35f });
	items.push_back({ baseKey + 0.2f, sx, sy + BODY_Y_OFFSET, BODY_W, BODY_H, bodyR, bodyG, bodyB, 1.f });

	if (showQuestMarker)
	{
		items.push_back({ baseKey + 0.3f, sx, sy + MARKER_Y_OFFSET, MARKER_SIZE, MARKER_SIZE, 1.0f, 0.9f, 0.1f, 1.f });
	}
}

void Game::Render(Renderer* renderer) const
{
	std::vector<DrawItem> items;
	items.reserve(WORLD_SIZE * WORLD_SIZE + m_Villagers.size() * 3 + 3);

	for (int y = 0; y < WORLD_SIZE; ++y)
	{
		for (int x = 0; x < WORLD_SIZE; ++x)
		{
			float sx, sy;
			ProjectToScreen((float)x, (float)y, sx, sy);
			float r, g, b;
			GetTileColor(x, y, r, g, b);
			items.push_back({ (float)(x + y), sx, sy, TILE_DRAW_W, TILE_DRAW_H, r, g, b, 1.f });
		}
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
	std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b)
	{
		return a.sortKey < b.sortKey;
	});

	for (const DrawItem& item : items)
	{
		renderer->DrawSolidRect(item.screenX, item.screenY, 0.f, item.sizeX, item.sizeY,
			item.r, item.g, item.b, item.a);
	}
}
