/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"
#include <iostream>
#include "Dependencies\glew.h"
#include "Dependencies\freeglut.h"

#include "Renderer.h"
#include "Game.h"

Renderer *g_Renderer = NULL;
Game *g_Game = NULL;

int g_LastTimeMs = 0;
float g_Accumulator = 0.f;
const float FIXED_DT = 1.0f / 60.0f; // fixed-timestep simulation, decoupled from render rate

void RenderScene(void)
{
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glClearColor(0.53f, 0.72f, 0.82f, 1.0f);

	g_Game->Render(g_Renderer);

	glutSwapBuffers();
}

void Idle(void)
{
	int nowMs = glutGet(GLUT_ELAPSED_TIME);
	float frameTime = (nowMs - g_LastTimeMs) / 1000.0f;
	g_LastTimeMs = nowMs;

	if (frameTime > 0.25f) frameTime = 0.25f; // avoid a spiral of death after a stall

	g_Accumulator += frameTime;
	while (g_Accumulator >= FIXED_DT)
	{
		g_Game->Update(FIXED_DT);
		g_Accumulator -= FIXED_DT;
	}

	RenderScene();
}

void MouseInput(int button, int state, int x, int y)
{
}

void KeyInput(unsigned char key, int x, int y)
{
	g_Game->OnKeyDown(key);
}

void KeyUpInput(unsigned char key, int x, int y)
{
	g_Game->OnKeyUp(key);
}

void SpecialKeyInput(int key, int x, int y)
{
}

int main(int argc, char **argv)
{
	// Initialize GL things
	glutInit(&argc, argv);
	glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
	glutInitWindowPosition(0, 0);
	glutInitWindowSize(500, 500);
	glutCreateWindow("Game Software Engineering KPU");

	glewInit();
	if (glewIsSupported("GL_VERSION_3_0"))
	{
		std::cout << " GLEW Version is 3.0\n ";
	}
	else
	{
		std::cout << "GLEW 3.0 not supported\n ";
	}

	// Initialize Renderer
	g_Renderer = new Renderer(500, 500);
	if (!g_Renderer->IsInitialized())
	{
		std::cout << "Renderer could not be initialized.. \n";
	}

	g_Game = new Game();
	g_LastTimeMs = glutGet(GLUT_ELAPSED_TIME);

	std::cout << "=== 마을 튜토리얼 ===\n";
	std::cout << "WASD: 이동, SPACE: 근처 마을 사람에게 인사\n";
	std::cout << "보라색 마을 사람 3명과 인사를 나누면 튜토리얼이 끝납니다.\n";

	glutDisplayFunc(RenderScene);
	glutIdleFunc(Idle);
	glutKeyboardFunc(KeyInput);
	glutKeyboardUpFunc(KeyUpInput);
	glutMouseFunc(MouseInput);
	glutSpecialFunc(SpecialKeyInput);

	glutMainLoop();

	delete g_Game;
	delete g_Renderer;

    return 0;
}

