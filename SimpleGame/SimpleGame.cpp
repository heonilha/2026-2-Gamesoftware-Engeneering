/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include "Dependencies\glew.h"
#include "Dependencies\freeglut.h"

#include "Context.h"
#include "Game.h"
#include "SaveData.h"
#include "Input.h"
#include "Renderer.h"
#include "World.h"

namespace
{
	const int WINDOW_W = 1280;
	const int WINDOW_H = 720;
	const float FIXED_DT = 1.0f / 60.0f; // fixed-timestep simulation, decoupled from render rate

	Renderer* g_Renderer = nullptr;
	Game* g_Game = nullptr;
	int g_LastTimeMs = 0;
	float g_Accumulator = 0.f;

	// --shot <file> [--scene N] [--frames N] [--seed N]: render a scripted scene and save a PNG
	std::string g_ShotPath;
	int g_ShotFrames = 90;
	int g_Frame = 0;

	// --record <tape> / --replay <tape> [--fast]: deterministic input tapes (Replay.h)
	bool g_ReplayFast = false;
}

void RenderScene()
{
	if (!g_ShotPath.empty() && !g_Game->IsBusy() && ++g_Frame >= g_ShotFrames)
	{
		g_Game->RequestScreenshot(g_ShotPath);
		g_Game->Render();
		exit(0);
	}
	g_Game->Render();
	glutSwapBuffers();
}

void Idle()
{
	if (!g_ShotPath.empty())
	{
		g_Game->Update(FIXED_DT);
		glutPostRedisplay();
		return;
	}
	if (g_Game->WantsQuit())
	{
		g_Game->OnWindowClose();   // closes a record/replay tape
		exit(g_Game->ExitCode());
	}
	if (g_ReplayFast && g_Game->Replaying())
	{
		for (int i = 0; i < 8 && !g_Game->WantsQuit(); ++i)   // as fast as it renders, 8 ticks a frame
			g_Game->Update(FIXED_DT);
		glutPostRedisplay();
		return;
	}
	const int nowMs = glutGet(GLUT_ELAPSED_TIME);
	float frameTime = (nowMs - g_LastTimeMs) / 1000.0f;
	g_LastTimeMs = nowMs;
	if (frameTime > 0.25f)
		frameTime = 0.25f; // avoid a spiral of death after a stall

	g_Accumulator += frameTime;
	while (g_Accumulator >= FIXED_DT)
	{
		g_Game->Update(FIXED_DT);
		g_Accumulator -= FIXED_DT;
	}
	glutPostRedisplay();
}

// freeglut exits the process right after this, while the window still exists
void Close()
{
	g_Game->OnWindowClose();
}

void Reshape(int w, int h)
{
	g_Renderer->Resize(w, h);
}

int main(int argc, char** argv)
{
	int scene = 0;
	unsigned long seed = 0;
	bool hasSeed = false;
	int mapCheck = 0;
	// --monitor host:port | off, --world <id>: where the live state feed goes (Tools/monitor)
	std::string monitor = "127.0.0.1:7770";
	std::string worldId = "haetsal";
	std::string recordPath, replayPath, arrivedFrom;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "--fast") == 0)
			g_ReplayFast = true;
		// --savecheck: upgrade a format-2 save in logs/savecheck and verify it (exit 0 = ok)
		if (strcmp(argv[i], "--savecheck") == 0)
			return SaveData::SelfTest() ? 0 : 1;
	}
	for (int i = 1; i + 1 < argc; ++i)
	{
		if (strcmp(argv[i], "--shot") == 0)
			g_ShotPath = argv[++i];
		else if (strcmp(argv[i], "--scene") == 0)
			scene = atoi(argv[++i]);
		else if (strcmp(argv[i], "--frames") == 0)
			g_ShotFrames = atoi(argv[++i]);
		else if (strcmp(argv[i], "--seed") == 0)
		{
			seed = strtoul(argv[++i], nullptr, 10);
			hasSeed = true;
		}
		else if (strcmp(argv[i], "--mapcheck") == 0)
			mapCheck = atoi(argv[++i]);
		else if (strcmp(argv[i], "--monitor") == 0)
			monitor = argv[++i];
		else if (strcmp(argv[i], "--world") == 0)
			worldId = argv[++i];
		else if (strcmp(argv[i], "--record") == 0)
			recordPath = argv[++i];
		else if (strcmp(argv[i], "--replay") == 0)
			replayPath = argv[++i];
		// --from <world id> [--save <path>]: started by another world's gate (WorldGate.h);
		// the shared save is always our own save/save.json, so --save is only read by other worlds
		else if (strcmp(argv[i], "--from") == 0)
			arrivedFrom = argv[++i];
		else if (strcmp(argv[i], "--save") == 0)
			++i;
	}

	glutInit(&argc, argv);
	glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
	glutInitWindowPosition(40, 40);
	glutInitWindowSize(WINDOW_W, WINDOW_H);
	glutCreateWindow("Haetsal Village");

	glewInit();
	if (!glewIsSupported("GL_VERSION_3_3"))
		std::cout << "OpenGL 3.3 is not supported on this GPU.\n";

	HWND hwnd = WindowFromDC(wglGetCurrentDC());
	Input::SetWindow(hwnd);
	SetWindowTextW(hwnd, L"햇살마을 - 게임소프트웨어공학");

	g_Renderer = new Renderer(WINDOW_W, WINDOW_H);
	if (!g_Renderer->IsInitialized())
		std::cout << "Renderer could not be initialized..\n";

	if (mapCheck > 0)
	{
		// --mapcheck N [--seed S]: generate N overworlds and verify, using only the runtime
		// collision test, that every walkable spot can be reached from the hub.
		GameContext ctx;
		ctx.r = g_Renderer;
		ctx.atlas.Load(g_Renderer, "./Assets/atlas.png", "./Assets/atlas.txt");
		ctx.rpg.Load("./Assets/data/rpg.txt");
		ctx.worldDef.Load("./Assets/data/world.txt");
		const FieldDef& field = ctx.rpg.Field();
		int failures = 0;
		for (int i = 0; i < mapCheck; ++i)
		{
			const uint32_t s = (hasSeed ? (uint32_t)seed : ctx.worldDef.seed) + (uint32_t)i;
			WorldDef def = ctx.worldDef;
			def.seed = s;
			World world;
			OverworldLayout layout;
			world.BuildOverworld(g_Renderer, ctx.atlas, def, field.population, field.chests, layout);
			int walkable = 0;
			const int unreachable = world.CountUnreachableWalkable(layout.start.x, layout.start.y, &walkable);
			std::cout << "  seed " << s << ": walkable " << walkable << ", unreachable " << unreachable
				<< (unreachable > 0 ? "  <-- FAIL" : "") << "\n";
			if (unreachable > 0)
				++failures;
			world.Release(g_Renderer);
		}
		std::cout << "mapcheck: " << (mapCheck - failures) << " / " << mapCheck << " maps fully reachable\n";
		return failures == 0 ? 0 : 1;
	}

	g_Game = new Game(g_Renderer);
	g_Game->SetArrivedFrom(arrivedFrom);
	if (g_ShotPath.empty() && monitor != "off")
	{
		const size_t colon = monitor.rfind(':');
		const std::string host = colon == std::string::npos ? monitor : monitor.substr(0, colon);
		const int port = colon == std::string::npos ? 7770 : atoi(monitor.c_str() + colon + 1);
		g_Game->ConfigureMonitor(host, port, worldId);
	}

	if (!g_ShotPath.empty())
	{
		g_Game->SetInputEnabled(false);
		g_Game->SetDebugScene(scene, (uint32_t)seed, hasSeed);
	}
	else if (!replayPath.empty())
	{
		if (!g_Game->ConfigureReplay(replayPath))
			return 1;
	}
	else if (!recordPath.empty())
		g_Game->ConfigureRecord(recordPath, scene);
	else if (hasSeed)
		g_Game->SetDebugScene(-1, (uint32_t)seed, true);
	g_LastTimeMs = glutGet(GLUT_ELAPSED_TIME);

	glutDisplayFunc(RenderScene);
	glutIdleFunc(Idle);
	glutReshapeFunc(Reshape);
	glutCloseFunc(Close);
	glutIgnoreKeyRepeat(1);

	glutMainLoop();

	delete g_Game;
	delete g_Renderer;
	return 0;
}
