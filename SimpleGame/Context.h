#pragma once

#include "Atlas.h"
#include "Dialogue.h"
#include "Font.h"
#include "Input.h"
#include "Monitor.h"
#include "Renderer.h"
#include "Rpg.h"
#include "Rumor.h"
#include "World.h"
#include "WorldData.h"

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

	// The open world is generated once per run and shared by the title backdrop and the game.
	WorldDef worldDef;
	RumorDB rumorDB;
	World world;
	OverworldLayout layout;
	bool worldReady = false;
	std::string arrivedFrom;   // --from <world id>: came here from another student's world (WorldGate.h)

	PlayerProgress player;
	MonitorClient monitor;   // live state feed to the local monitoring server
	float time = 0.f;

	bool CreateFonts();   // needs only GDI + GL, usable before assets exist (loading screen)
	bool LoadAssets();
	bool BuildWorld();    // after LoadAssets: data files + the overworld generator
};
