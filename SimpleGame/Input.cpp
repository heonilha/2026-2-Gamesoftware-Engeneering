#include "stdafx.h"
#include "Input.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
	HWND s_Window = nullptr;

	bool KeyDown(int vk)
	{
		return (GetAsyncKeyState(vk) & 0x8000) != 0;
	}
}

void Input::SetWindow(void* hwnd)
{
	s_Window = static_cast<HWND>(hwnd);
}

void Input::Poll()
{
	for (int i = 0; i < Count; ++i)
		m_Prev[i] = m_Now[i];

	const bool focused = m_Enabled && s_Window && GetForegroundWindow() == s_Window;
	if (!focused)
	{
		for (bool& k : m_Now)
			k = false;
		return;
	}
	m_Now[Up] = KeyDown('W') || KeyDown(VK_UP);
	m_Now[Down] = KeyDown('S') || KeyDown(VK_DOWN);
	m_Now[Left] = KeyDown('A') || KeyDown(VK_LEFT);
	m_Now[Right] = KeyDown('D') || KeyDown(VK_RIGHT);
	m_Now[Confirm] = KeyDown(VK_SPACE) || KeyDown(VK_RETURN) || KeyDown('E');
	m_Now[Screenshot] = KeyDown(VK_F12);
}
