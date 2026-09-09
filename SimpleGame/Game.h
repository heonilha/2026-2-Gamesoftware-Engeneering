#pragma once

#include <vector>

class Renderer;

// 5-minute tutorial prototype: quarter-view (2.5D) village.
// Move with WASD, press SPACE near a villager to greet them.
// Greeting all 3 highlighted villagers completes the tutorial.
class Game
{
public:
	Game();

	void OnKeyDown(unsigned char key);
	void OnKeyUp(unsigned char key);
	void Update(float deltaSeconds);
	void Render(Renderer* renderer) const;

private:
	struct Vec2
	{
		float x, y;
	};

	struct Villager
	{
		Vec2 pos;
		float r, g, b;
		bool isQuestTarget;
		bool greeted;
	};

	struct DrawItem
	{
		float sortKey; // world-space depth (worldX + worldY); higher draws later/on top
		float screenX, screenY;
		float sizeX, sizeY;
		float r, g, b, a;
	};

	void SetupVillage();
	void TryInteract();
	void GetTileColor(int x, int y, float& r, float& g, float& b) const;
	void ProjectToScreen(float worldX, float worldY, float& screenX, float& screenY) const;

	void PushRect(std::vector<DrawItem>& items, float depthKey, float screenX, float screenY,
		float sizeX, float sizeY, float r, float g, float b, float a) const;
	void PushOutlinedRect(std::vector<DrawItem>& items, float depthKey, float screenX, float screenY,
		float sizeX, float sizeY, float r, float g, float b, float a) const;

	void AddSkyDraws(std::vector<DrawItem>& items) const;
	void AddCharacterDraws(std::vector<DrawItem>& items, float worldX, float worldY,
		float outfitR, float outfitG, float outfitB, bool showQuestMarker) const;
	void AddTreeDraws(std::vector<DrawItem>& items, float worldX, float worldY) const;
	void AddBushDraws(std::vector<DrawItem>& items, float worldX, float worldY) const;

	static const int WORLD_SIZE = 8;

	bool m_MoveUp = false;
	bool m_MoveDown = false;
	bool m_MoveLeft = false;
	bool m_MoveRight = false;

	float m_TimeSeconds = 0.f;

	Vec2 m_PlayerPos;
	std::vector<Villager> m_Villagers;
	std::vector<Vec2> m_TreePositions;
	std::vector<Vec2> m_BushPositions;
	int m_GreetedCount = 0;
	bool m_QuestComplete = false;

	float m_CameraOffsetX = 0.f;
	float m_CameraOffsetY = 0.f;
};
