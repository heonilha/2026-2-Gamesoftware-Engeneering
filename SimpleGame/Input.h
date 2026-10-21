#pragma once

// Keyboard/mouse state polled with GetAsyncKeyState once per fixed update. Reading virtual-key
// state directly keeps WASD working even when the Korean IME is in Hangul mode (where
// GLUT's character callbacks would receive jamo instead of letters).
class Input
{
public:
	enum Key { Up, Down, Left, Right, Confirm, Screenshot, Attack, Potion, Stats, Cancel, MouseLeft, PkMode, Count };

	static void SetWindow(void* hwnd);

	void Poll();
	bool Held(Key k) const { return m_Now[k]; }
	bool Pressed(Key k) const { return m_Now[k] && !m_Prev[k]; }
	void SetEnabled(bool enabled) { m_Enabled = enabled; }

	// Cursor in client pixels (same space as the renderer); MouseMoved is true for one poll after movement.
	float MouseX() const { return m_MouseX; }
	float MouseY() const { return m_MouseY; }
	bool MouseMoved() const { return m_MouseMoved; }
	bool MouseInside() const { return m_MouseInside; }

private:
	bool m_Now[Count] = {};
	bool m_Prev[Count] = {};
	bool m_Enabled = true;
	float m_MouseX = -1.f, m_MouseY = -1.f;
	bool m_MouseMoved = false;
	bool m_MouseInside = false;
};
