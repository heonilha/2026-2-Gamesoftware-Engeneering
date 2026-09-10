#pragma once

#include <string>
#include <vector>

#include "Dependencies\glew.h"

struct Color
{
	float r = 1.f, g = 1.f, b = 1.f, a = 1.f;
	Color() = default;
	Color(float r_, float g_, float b_, float a_ = 1.f) : r(r_), g(g_), b(b_), a(a_) {}
	static Color Rgb(int r, int g, int b, float a = 1.f) { return Color(r / 255.f, g / 255.f, b / 255.f, a); }
	Color WithAlpha(float na) const { return Color(r, g, b, na); }
};

struct Texture
{
	GLuint id = 0;
	int w = 0;
	int h = 0;
};

struct PanelStyle
{
	float radius = 12.f;
	Color fillTop = Color(0.1f, 0.1f, 0.15f, 0.9f);
	Color fillBottom = Color(0.06f, 0.06f, 0.1f, 0.94f);
	Color border = Color(1.f, 1.f, 1.f, 0.f);
	float borderWidth = 0.f;
	Color shadow = Color(0.f, 0.f, 0.f, 0.35f);
	float shadowSize = 10.f;
	float shadowOffsetY = 4.f;
	float highlight = 0.f; // inner top-edge sheen
	bool inverseShadow = false; // darken outside the rect instead (vignette)
};

struct GroundParams
{
	float camX = 0.f, camY = 0.f; // iso-pixel position at the screen center
	float worldSize = 128.f;
	float time = 0.f;
	Texture mask, grass, dirt, stone, farm, sand, noise;
};

// Premultiplied-alpha 2D renderer: batched sprites, SDF rounded panels, and the
// full-screen terrain shader. Screen coordinates are pixels, origin top-left, y down.
class Renderer
{
public:
	Renderer(int windowSizeX, int windowSizeY);
	~Renderer();

	bool IsInitialized() const { return m_Initialized; }
	void Resize(int w, int h);
	int Width() const { return m_Width; }
	int Height() const { return m_Height; }

	Texture LoadTexture(const std::string& path, bool repeat, bool mipmaps);
	Texture CreateTexture(int w, int h, const unsigned char* rgbaPremultiplied, bool repeat, bool linear);
	void UpdateTexture(const Texture& tex, int x, int y, int w, int h, const unsigned char* rgbaPremultiplied);

	void BeginFrame(const Color& clear);
	void DrawSprite(const Texture& tex, float x, float y, float w, float h,
		float u0, float v0, float u1, float v1, const Color& c);
	void DrawQuad(const Texture& tex, const float xy[8], const float uv[8], const Color& c);
	void DrawRect(float x, float y, float w, float h, const Color& c);
	void Flush();

	void DrawPanel(float x, float y, float w, float h, const PanelStyle& style, float opacity = 1.f);
	void DrawGround(const GroundParams& p);

	bool SaveScreenshot(const std::string& path);

private:
	struct Vertex
	{
		float x, y, u, v;
		float r, g, b, a;
	};

	bool ReadFile(const std::string& filename, std::string* target);
	void AddShader(GLuint program, const char* text, GLenum type);
	GLuint CompileShaders(const std::string& vs, const std::string& fs);
	void PushVertex(float x, float y, float u, float v, const Color& c);

	bool m_Initialized = false;
	int m_Width = 0;
	int m_Height = 0;

	GLuint m_SpriteShader = 0;
	GLuint m_PanelShader = 0;
	GLuint m_GroundShader = 0;

	GLuint m_BatchVAO = 0;
	GLuint m_BatchVBO = 0;
	GLuint m_QuadVAO = 0;
	GLuint m_QuadVBO = 0;

	std::vector<Vertex> m_Vertices;
	GLuint m_BatchTexture = 0;
	Texture m_White;
};
