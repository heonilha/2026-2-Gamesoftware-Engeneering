#pragma once

#include <cstdint>

// Keyboard/mouse state polled with GetAsyncKeyState once per fixed update. Reading virtual-key
// state directly keeps WASD working even when the Korean IME is in Hangul mode (where
// GLUT's character callbacks would receive jamo instead of letters).
class Input
{
public:
	enum Key { Up, Down, Left, Right, Confirm, Screenshot, Attack, Potion, Stats, Cancel, MouseLeft, PkMode, Quests, Count };

	// Everything the simulation reads from the input in one tick (see Replay.h).
	struct Frame
	{
		uint32_t keys = 0;                 // bit k = Key k held
		int mx = -1, my = -1;              // cursor in client pixels
		bool inside = false;
		bool operator==(const Frame& o) const { return keys == o.keys && mx == o.mx && my == o.my && inside == o.inside; }
		bool operator!=(const Frame& o) const { return !(*this == o); }
	};

	static void SetWindow(void* hwnd);

	// Reads the keyboard and mouse, or - when replaying - takes the recorded frame instead.
	void Poll(const Frame* replay = nullptr);
	Frame Capture() const;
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
