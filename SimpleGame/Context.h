#pragma once

#include "Atlas.h"
#include "Dialogue.h"
#include "Font.h"
#include "Input.h"
#include "Monitor.h"
#include "Renderer.h"
#include "Rpg.h"

// Everything shared between scenes: rendering services, loaded assets and the player's
// persistent progression. Owned by Game; scenes hold a reference.
struct GameContext
{
	Renderer* r = nullptr;
	Input input;

	Atlas atlas;
	Atlas portraits;
	DialogueDB dialogues;
	RpgDatabase rpg;

	Font text, textBold, small, smallBold, title, huge, number, tiny;
	Texture grass, dirt, stone, farm, sand, forest, noise, dot;

	PlayerProgress player;
	MonitorClient monitor;   // live state feed to the local monitoring server
	float time = 0.f;

	bool CreateFonts();   // needs only GDI + GL, usable before assets exist (loading screen)
	bool LoadAssets();
};
