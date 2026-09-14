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

// Per-sprite shader effects, evaluated in Sprite.vs / Sprite.fs.
struct SpriteFx
{
	float flash = 0.f;      // 0..1 mix toward a flat flash color (hit feedback)
	float flashRed = 0.f;   // 0 = white flash, 1 = red flash
	float dissolve = 0.f;   // 0..1 noise dissolve with a glowing edge (death / spawn)
	float outline = 0.f;    // golden outer glow strength (elite monsters)
	float sway = 0.f;       // wind sway amplitude in pixels at the sprite's top edge
	float swayPhase = 0.f;
};

enum class FxType
{
	Glow = 0,        // soft radial light
	Ring = 1,        // expanding shockwave on the ground plane      p0 = radius 0..1, p1 = thickness
	Slash = 2,       // sword arc on the ground plane                 p0 = angle, p1 = progress, p2 = half arc
	TelegraphCircle = 3, // pulsing danger disc                       p0 = fill 0..1
	TelegraphLine = 4,   // charge lane                               p0 = angle, p1 = half width, p2 = fill
	Flame = 5,       // procedural campfire flame (upright)
	Pillar = 6,      // level-up light beam (upright)                 p0 = life 0..1
	Sparkle = 7,     // four-point twinkle                            p0 = rotation
};

struct FxParams
{
	FxType type = FxType::Glow;
	float cx = 0.f, cy = 0.f;   // center (screen px)
	float rx = 10.f, ry = 10.f; // half extents (screen px)
	Color color = Color(1.f, 1.f, 1.f, 1.f);
	Color color2 = Color(1.f, 1.f, 1.f, 1.f);
	float p0 = 0.f, p1 = 0.f, p2 = 0.f, p3 = 0.f;
	float additive = 1.f;       // 1 = pure additive light, 0 = normal alpha
};

struct GroundParams
{
	float camX = 0.f, camY = 0.f; // iso-pixel position at the screen center
	float worldSize = 128.f;
	float time = 0.f;
	float layerBScale = 0.25f;    // texture tiling of mask channel B (farm soil / forest floor)
	float wind = 1.f;             // strength of the moving grass wave shading
	Texture mask, grass, dirt, stone, layerB, sand, noise;
};

// Premultiplied-alpha 2D renderer: batched sprites with shader effects, SDF rounded panels,
// procedural SDF effects and the full-screen terrain shader.
// Screen coordinates are pixels, origin top-left, y down.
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
	void DeleteTexture(Texture& tex);

	void SetTime(float t) { m_Time = t; }
	void SetNoiseTexture(const Texture& tex) { m_Noise = tex; }

	void BeginFrame(const Color& clear);
	void DrawSprite(const Texture& tex, float x, float y, float w, float h,
		float u0, float v0, float u1, float v1, const Color& c, const SpriteFx* fx = nullptr);
	void DrawQuad(const Texture& tex, const float xy[8], const float uv[8], const Color& c);
	void DrawRect(float x, float y, float w, float h, const Color& c);
	void Flush();

	void DrawPanel(float x, float y, float w, float h, const PanelStyle& style, float opacity = 1.f);
	void DrawFx(const FxParams& fx);
	void DrawGround(const GroundParams& p);

	bool SaveScreenshot(const std::string& path);

private:
	struct Vertex
	{
		float x, y, u, v;
		float r, g, b, a;
		float flash, dissolve, outline, flashRed;
		float sway, swayPhase;
	};

	bool ReadFile(const std::string& filename, std::string* target);
	void AddShader(GLuint program, const char* text, GLenum type);
	GLuint CompileShaders(const std::string& vs, const std::string& fs);
	void PushVertex(float x, float y, float u, float v, const Color& c, const SpriteFx& fx, float sway);
	void BindBatchTexture(const Texture& tex);
	void DrawScreenQuad(float x0, float y0, float x1, float y1);

	bool m_Initialized = false;
	int m_Width = 0;
	int m_Height = 0;
	float m_Time = 0.f;

	GLuint m_SpriteShader = 0;
	GLuint m_PanelShader = 0;
	GLuint m_FxShader = 0;
	GLuint m_GroundShader = 0;

	GLuint m_BatchVAO = 0;
	GLuint m_BatchVBO = 0;
	GLuint m_QuadVAO = 0;
	GLuint m_QuadVBO = 0;

	std::vector<Vertex> m_Vertices;
	Texture m_BatchTexture;
	Texture m_White;
	Texture m_Noise;
};
