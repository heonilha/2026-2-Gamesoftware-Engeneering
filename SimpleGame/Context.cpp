#include "stdafx.h"
#include "Context.h"

#include <cmath>
#include <vector>

bool GameContext::CreateFonts()
{
	bool ok = text.Create(r, L"Malgun Gothic", 23, false);
	ok = textBold.Create(r, L"Malgun Gothic", 23, true) && ok;
	ok = small.Create(r, L"Malgun Gothic", 17, false) && ok;
	ok = smallBold.Create(r, L"Malgun Gothic", 17, true) && ok;
	ok = tiny.Create(r, L"Malgun Gothic", 14, true) && ok;
	ok = title.Create(r, L"Malgun Gothic", 46, true) && ok;
	ok = huge.Create(r, L"Malgun Gothic", 76, true) && ok;
	ok = number.Create(r, L"Malgun Gothic", 26, true) && ok;

	// soft round dot used for particles, minimap markers and glows
	std::vector<unsigned char> px(32 * 32 * 4);
	for (int y = 0; y < 32; ++y)
	{
		for (int x = 0; x < 32; ++x)
		{
			const float dx = (x + 0.5f - 16.f) / 16.f, dy = (y + 0.5f - 16.f) / 16.f;
			float a = 1.f - std::sqrt(dx * dx + dy * dy);
			a = a < 0.f ? 0.f : a;
			const unsigned char v = (unsigned char)(std::pow(a, 0.8f) * 255.f);
			unsigned char* p = &px[(y * 32 + x) * 4];
			p[0] = p[1] = p[2] = p[3] = v;
		}
	}
	dot = r->CreateTexture(32, 32, px.data(), false, true);
	return ok;
}

bool GameContext::LoadAssets()
{
	bool ok = atlas.Load(r, "./Assets/atlas.png", "./Assets/atlas.txt");
	ok = portraits.Load(r, "./Assets/portraits.png", "./Assets/portraits.txt") && ok;
	ok = dialogues.Load("./Assets/dialogue.txt") && ok;
	ok = rpg.Load("./Assets/data/rpg.txt") && ok;

	grass = r->LoadTexture("./Assets/tex_grass.png", true, true);
	dirt = r->LoadTexture("./Assets/tex_dirt.png", true, true);
	stone = r->LoadTexture("./Assets/tex_stone.png", true, true);
	farm = r->LoadTexture("./Assets/tex_farm.png", true, true);
	sand = r->LoadTexture("./Assets/tex_sand.png", true, true);
	forest = r->LoadTexture("./Assets/tex_forest.png", true, true);
	noise = r->LoadTexture("./Assets/tex_noise.png", true, true);
	r->SetNoiseTexture(noise);

	player.Reset();
	return ok && grass.id && forest.id && noise.id;
}

bool GameContext::BuildWorld()
{
	bool ok = worldDef.Load("./Assets/data/world.txt");
	worldDef.LoadEvents("./Assets/data/events.txt");
	worldDef.LoadRoutines("./Assets/data/schedule.txt");
	worldDef.LoadQuests("./Assets/data/quests.txt");
	ok = rumorDB.Load("./Assets/data/rumors.txt") && ok;
	if (worldDef.villages.empty())
		return false;
	const FieldDef& f = rpg.Field();
	world.BuildOverworld(r, atlas, worldDef, f.population, f.chests, layout);
	worldReady = true;
	return ok;
}
