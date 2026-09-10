#pragma once

// Keyboard state polled with GetAsyncKeyState once per fixed update. Reading virtual-key
// state directly keeps WASD working even when the Korean IME is in Hangul mode (where
// GLUT's character callbacks would receive jamo instead of letters).
class Input
{
public:
	enum Key { Up, Down, Left, Right, Confirm, Screenshot, Count };

	static void SetWindow(void* hwnd);

	void Poll();
	bool Held(Key k) const { return m_Now[k]; }
	bool Pressed(Key k) const { return m_Now[k] && !m_Prev[k]; }
	void SetEnabled(bool enabled) { m_Enabled = enabled; }

private:
	bool m_Now[Count] = {};
	bool m_Prev[Count] = {};
	bool m_Enabled = true;
};
