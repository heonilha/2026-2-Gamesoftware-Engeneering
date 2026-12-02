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

Input::Frame Input::Capture() const
{
	Frame f;
	for (int i = 0; i < Count; ++i)
		if (m_Now[i])
			f.keys |= 1u << i;
	f.mx = (int)m_MouseX;
	f.my = (int)m_MouseY;
	f.inside = m_MouseInside;
	return f;
}

void Input::Poll(const Frame* replay)
{
	for (int i = 0; i < Count; ++i)
		m_Prev[i] = m_Now[i];
	m_MouseMoved = false;

	if (replay)
	{
		for (int i = 0; i < Count; ++i)
			m_Now[i] = (replay->keys >> i & 1u) != 0;
		const float x = (float)replay->mx, y = (float)replay->my;
		m_MouseMoved = x != m_MouseX || y != m_MouseY;
		m_MouseX = x;
		m_MouseY = y;
		m_MouseInside = replay->inside;
		return;
	}

	const bool focused = m_Enabled && s_Window && GetForegroundWindow() == s_Window;
	if (!focused)
	{
		for (bool& k : m_Now)
			k = false;
		m_MouseInside = false;
		return;
	}
	m_Now[Up] = KeyDown('W') || KeyDown(VK_UP);
	m_Now[Down] = KeyDown('S') || KeyDown(VK_DOWN);
	m_Now[Left] = KeyDown('A') || KeyDown(VK_LEFT);
	m_Now[Right] = KeyDown('D') || KeyDown(VK_RIGHT);
	m_Now[Confirm] = KeyDown(VK_SPACE) || KeyDown(VK_RETURN) || KeyDown('E');
	m_Now[Screenshot] = KeyDown(VK_F12);
	m_Now[Attack] = KeyDown('J');
	m_Now[Potion] = KeyDown('Q') || KeyDown('1');
	m_Now[Stats] = KeyDown('C') || KeyDown(VK_TAB);
	m_Now[Cancel] = KeyDown(VK_ESCAPE);
	m_Now[MouseLeft] = KeyDown(VK_LBUTTON);
	m_Now[PkMode] = KeyDown('P');
	m_Now[Quests] = KeyDown('L');

	POINT pt;
	RECT rc;
	if (GetCursorPos(&pt) && ScreenToClient(s_Window, &pt) && GetClientRect(s_Window, &rc))
	{
		const float x = (float)pt.x, y = (float)pt.y;
		m_MouseMoved = x != m_MouseX || y != m_MouseY;
		m_MouseX = x;
		m_MouseY = y;
		m_MouseInside = pt.x >= 0 && pt.y >= 0 && pt.x < rc.right && pt.y < rc.bottom;
		if (!m_MouseInside)
			m_Now[MouseLeft] = false;
	}
}
