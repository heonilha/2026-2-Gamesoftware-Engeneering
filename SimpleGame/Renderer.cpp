#include "stdafx.h"
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
// gdiplus.h expects min/max, which NOMINMAX removes from windows.h.
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

namespace
{
	const size_t MAX_BATCH_VERTICES = 6 * 4096;

	void EnsureGdiplus()
	{
		static ULONG_PTR token = 0;
		if (token == 0)
		{
			Gdiplus::GdiplusStartupInput input;
			Gdiplus::GdiplusStartup(&token, &input, nullptr);
		}
	}

	std::wstring Widen(const std::string& s)
	{
		int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
		std::wstring w(n > 0 ? n - 1 : 0, L'\0');
		if (n > 1)
			MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
		return w;
	}

	bool GetEncoderClsid(const WCHAR* mime, CLSID* clsid)
	{
		UINT num = 0, size = 0;
		Gdiplus::GetImageEncodersSize(&num, &size);
		if (size == 0)
			return false;
		std::vector<unsigned char> buf(size);
		Gdiplus::ImageCodecInfo* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
		Gdiplus::GetImageEncoders(num, size, info);
		for (UINT i = 0; i < num; ++i)
		{
			if (wcscmp(info[i].MimeType, mime) == 0)
			{
				*clsid = info[i].Clsid;
				return true;
			}
		}
		return false;
	}

	GLint U(GLuint program, const char* name)
	{
		return glGetUniformLocation(program, name);
	}

	void SetColor(GLuint program, const char* name, const Color& c)
	{
		glUniform4f(U(program, name), c.r, c.g, c.b, c.a);
	}

	const SpriteFx NO_FX;
}

Renderer::Renderer(int windowSizeX, int windowSizeY)
{
	m_Width = windowSizeX;
	m_Height = windowSizeY;

	m_SpriteShader = CompileShaders("./Shaders/Sprite.vs", "./Shaders/Sprite.fs");
	m_PanelShader = CompileShaders("./Shaders/Screen.vs", "./Shaders/Panel.fs");
	m_FxShader = CompileShaders("./Shaders/Screen.vs", "./Shaders/Fx.fs");
	m_GroundShader = CompileShaders("./Shaders/Screen.vs", "./Shaders/Ground.fs");

	glGenVertexArrays(1, &m_BatchVAO);
	glGenBuffers(1, &m_BatchVBO);
	glBindVertexArray(m_BatchVAO);
	glBindBuffer(GL_ARRAY_BUFFER, m_BatchVBO);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_VERTICES * sizeof(Vertex), nullptr, GL_STREAM_DRAW);
	const GLint sizes[5] = { 2, 2, 4, 4, 2 };
	size_t offset = 0;
	for (GLuint i = 0; i < 5; ++i)
	{
		glEnableVertexAttribArray(i);
		glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offset);
		offset += sizeof(float) * sizes[i];
	}

	glGenVertexArrays(1, &m_QuadVAO);
	glGenBuffers(1, &m_QuadVBO);
	glBindVertexArray(m_QuadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 12, nullptr, GL_STREAM_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, (void*)0);
	glBindVertexArray(0);

	const unsigned char white[4] = { 255, 255, 255, 255 };
	m_White = CreateTexture(1, 1, white, false, true);
	m_Noise = m_White;

	m_Vertices.reserve(MAX_BATCH_VERTICES);

	m_Initialized = m_SpriteShader != 0 && m_PanelShader != 0 && m_FxShader != 0 && m_GroundShader != 0;
}

Renderer::~Renderer()
{
	glDeleteBuffers(1, &m_BatchVBO);
	glDeleteBuffers(1, &m_QuadVBO);
	glDeleteVertexArrays(1, &m_BatchVAO);
	glDeleteVertexArrays(1, &m_QuadVAO);
	glDeleteTextures(1, &m_White.id);
}

void Renderer::Resize(int w, int h)
{
	m_Width = std::max(1, w);
	m_Height = std::max(1, h);
}

// ---------------------------------------------------------------------------
// shaders
// ---------------------------------------------------------------------------
bool Renderer::ReadFile(const std::string& filename, std::string* target)
{
	std::ifstream file(filename);
	if (file.fail())
	{
		std::cout << filename << " file loading failed..\n";
		return false;
	}
	std::string line;
	while (std::getline(file, line))
	{
		target->append(line);
		target->append("\n");
	}
	return true;
}

void Renderer::AddShader(GLuint program, const char* text, GLenum type)
{
	GLuint obj = glCreateShader(type);
	const GLchar* p[1] = { text };
	GLint len[1] = { (GLint)strlen(text) };
	glShaderSource(obj, 1, p, len);
	glCompileShader(obj);

	GLint success = 0;
	glGetShaderiv(obj, GL_COMPILE_STATUS, &success);
	if (!success)
	{
		GLchar log[1024];
		glGetShaderInfoLog(obj, 1024, nullptr, log);
		std::cout << "Error compiling shader type " << type << ": " << log << "\n";
	}
	glAttachShader(program, obj);
	glDeleteShader(obj);
}

GLuint Renderer::CompileShaders(const std::string& filenameVS, const std::string& filenameFS)
{
	std::string vs, fs;
	if (!ReadFile(filenameVS, &vs) || !ReadFile(filenameFS, &fs))
		return 0;

	GLuint program = glCreateProgram();
	AddShader(program, vs.c_str(), GL_VERTEX_SHADER);
	AddShader(program, fs.c_str(), GL_FRAGMENT_SHADER);
	glLinkProgram(program);

	GLint success = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &success);
	if (!success)
	{
		GLchar log[1024];
		glGetProgramInfoLog(program, sizeof(log), nullptr, log);
		std::cout << filenameVS << ", " << filenameFS << " link error\n" << log;
		glDeleteProgram(program);
		return 0;
	}
	return program;
}

// ---------------------------------------------------------------------------
// textures
// ---------------------------------------------------------------------------
Texture Renderer::CreateTexture(int w, int h, const unsigned char* rgba, bool repeat, bool linear)
{
	Texture t;
	t.w = w;
	t.h = h;
	glGenTextures(1, &t.id);
	glBindTexture(GL_TEXTURE_2D, t.id);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	const GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
	return t;
}

void Renderer::UpdateTexture(const Texture& tex, int x, int y, int w, int h, const unsigned char* rgba)
{
	Flush();
	glBindTexture(GL_TEXTURE_2D, tex.id);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

void Renderer::DeleteTexture(Texture& tex)
{
	if (tex.id)
	{
		Flush();
		glDeleteTextures(1, &tex.id);
	}
	tex = Texture();
}

Texture Renderer::LoadTexture(const std::string& path, bool repeat, bool mipmaps)
{
	EnsureGdiplus();
	std::vector<unsigned char> pixels;
	int w = 0, h = 0;
	{
		Gdiplus::Bitmap bmp(Widen(path).c_str());
		if (bmp.GetLastStatus() != Gdiplus::Ok)
		{
			std::cout << "Texture load failed: " << path << "\n";
			return Texture();
		}
		w = (int)bmp.GetWidth();
		h = (int)bmp.GetHeight();
		Gdiplus::Rect rect(0, 0, w, h);
		Gdiplus::BitmapData data;
		bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data);
		pixels.resize((size_t)w * h * 4);
		for (int y = 0; y < h; ++y)
		{
			const unsigned char* row = static_cast<const unsigned char*>(data.Scan0) + (size_t)y * data.Stride;
			unsigned char* dst = &pixels[(size_t)y * w * 4];
			for (int x = 0; x < w; ++x)
			{
				const unsigned int a = row[x * 4 + 3];
				// premultiply so linear filtering and blending never produce dark fringes
				dst[x * 4 + 0] = (unsigned char)((row[x * 4 + 2] * a + 127) / 255);
				dst[x * 4 + 1] = (unsigned char)((row[x * 4 + 1] * a + 127) / 255);
				dst[x * 4 + 2] = (unsigned char)((row[x * 4 + 0] * a + 127) / 255);
				dst[x * 4 + 3] = (unsigned char)a;
			}
		}
		bmp.UnlockBits(&data);
	}

	Texture t = CreateTexture(w, h, pixels.data(), repeat, true);
	if (mipmaps)
	{
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		if (GLEW_EXT_texture_filter_anisotropic)
			glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.f);
	}
	return t;
}

// ---------------------------------------------------------------------------
// sprite batch
// ---------------------------------------------------------------------------
void Renderer::BeginFrame(const Color& clear)
{
	glViewport(0, 0, m_Width, m_Height);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glClearColor(clear.r, clear.g, clear.b, clear.a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	m_Vertices.clear();
	m_BatchTexture = Texture();
}

void Renderer::PushVertex(float x, float y, float u, float v, const Color& c, const SpriteFx& fx, float sway)
{
	m_Vertices.push_back({ x, y, u, v, c.r, c.g, c.b, c.a, fx.flash, fx.dissolve, fx.outline, fx.flashRed, sway, fx.swayPhase });
}

void Renderer::BindBatchTexture(const Texture& tex)
{
	if (tex.id != m_BatchTexture.id || m_Vertices.size() + 6 > MAX_BATCH_VERTICES)
	{
		Flush();
		m_BatchTexture = tex;
	}
}

void Renderer::DrawSprite(const Texture& tex, float x, float y, float w, float h,
	float u0, float v0, float u1, float v1, const Color& c, const SpriteFx* fx)
{
	if (tex.id == 0)
		return;
	BindBatchTexture(tex);
	const SpriteFx& f = fx ? *fx : NO_FX;
	// sway only moves the top edge so the sprite stays planted on the ground
	const float s = f.sway;
	PushVertex(x, y, u0, v0, c, f, s);
	PushVertex(x + w, y, u1, v0, c, f, s);
	PushVertex(x + w, y + h, u1, v1, c, f, 0.f);
	PushVertex(x, y, u0, v0, c, f, s);
	PushVertex(x + w, y + h, u1, v1, c, f, 0.f);
	PushVertex(x, y + h, u0, v1, c, f, 0.f);
}

void Renderer::DrawQuad(const Texture& tex, const float xy[8], const float uv[8], const Color& c)
{
	if (tex.id == 0)
		return;
	BindBatchTexture(tex);
	const int order[6] = { 0, 1, 2, 0, 2, 3 };
	for (int i : order)
		PushVertex(xy[i * 2], xy[i * 2 + 1], uv[i * 2], uv[i * 2 + 1], c, NO_FX, 0.f);
}

void Renderer::DrawRect(float x, float y, float w, float h, const Color& c)
{
	DrawSprite(m_White, x, y, w, h, 0.f, 0.f, 1.f, 1.f, c);
}

void Renderer::Flush()
{
	if (m_Vertices.empty())
		return;
	glUseProgram(m_SpriteShader);
	glUniform2f(U(m_SpriteShader, "u_Screen"), (float)m_Width, (float)m_Height);
	glUniform1f(U(m_SpriteShader, "u_Time"), m_Time);
	glUniform2f(U(m_SpriteShader, "u_TexelSize"), 1.f / std::max(1, m_BatchTexture.w), 1.f / std::max(1, m_BatchTexture.h));
	glUniform1i(U(m_SpriteShader, "u_Tex"), 0);
	glUniform1i(U(m_SpriteShader, "u_Noise"), 1);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, m_Noise.id);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_BatchTexture.id);
	glBindVertexArray(m_BatchVAO);
	glBindBuffer(GL_ARRAY_BUFFER, m_BatchVBO);
	glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_VERTICES * sizeof(Vertex), nullptr, GL_STREAM_DRAW);
	glBufferSubData(GL_ARRAY_BUFFER, 0, m_Vertices.size() * sizeof(Vertex), m_Vertices.data());
	glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m_Vertices.size());
	glBindVertexArray(0);
	m_Vertices.clear();
}

// ---------------------------------------------------------------------------
// panels, effects & ground
// ---------------------------------------------------------------------------
void Renderer::DrawScreenQuad(float x0, float y0, float x1, float y1)
{
	const float quad[12] = { x0, y0, x1, y0, x1, y1, x0, y0, x1, y1, x0, y1 };
	glBindVertexArray(m_QuadVAO);
	glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);
}

void Renderer::DrawPanel(float x, float y, float w, float h, const PanelStyle& s, float opacity)
{
	if (opacity <= 0.f)
		return;
	Flush();
	const float m = s.shadowSize * 2.f + std::abs(s.shadowOffsetY) + 2.f;

	glUseProgram(m_PanelShader);
	glUniform2f(U(m_PanelShader, "u_Screen"), (float)m_Width, (float)m_Height);
	glUniform4f(U(m_PanelShader, "u_Rect"), x, y, w, h);
	glUniform1f(U(m_PanelShader, "u_Radius"), s.radius);
	SetColor(m_PanelShader, "u_Fill0", s.fillTop);
	SetColor(m_PanelShader, "u_Fill1", s.fillBottom);
	SetColor(m_PanelShader, "u_Border", s.border);
	glUniform1f(U(m_PanelShader, "u_BorderWidth"), s.borderWidth);
	SetColor(m_PanelShader, "u_Shadow", s.shadow);
	glUniform1f(U(m_PanelShader, "u_ShadowSize"), std::max(0.5f, s.shadowSize));
	glUniform1f(U(m_PanelShader, "u_ShadowOffset"), s.shadowOffsetY);
	glUniform1f(U(m_PanelShader, "u_Highlight"), s.highlight);
	glUniform1f(U(m_PanelShader, "u_InverseShadow"), s.inverseShadow ? 1.f : 0.f);
	glUniform1f(U(m_PanelShader, "u_Opacity"), opacity);

	if (s.inverseShadow)
		DrawScreenQuad(0.f, 0.f, (float)m_Width, (float)m_Height);
	else
		DrawScreenQuad(x - m, y - m, x + w + m, y + h + m);
}

void Renderer::DrawFx(const FxParams& fx)
{
	if (fx.color.a <= 0.f)
		return;
	Flush();
	glUseProgram(m_FxShader);
	glUniform2f(U(m_FxShader, "u_Screen"), (float)m_Width, (float)m_Height);
	glUniform4f(U(m_FxShader, "u_Rect"), fx.cx, fx.cy, fx.rx, fx.ry);
	glUniform1i(U(m_FxShader, "u_Type"), (int)fx.type);
	SetColor(m_FxShader, "u_Color", fx.color);
	SetColor(m_FxShader, "u_Color2", fx.color2);
	glUniform4f(U(m_FxShader, "u_Params"), fx.p0, fx.p1, fx.p2, fx.p3);
	glUniform1f(U(m_FxShader, "u_Additive"), fx.additive);
	glUniform1f(U(m_FxShader, "u_Time"), m_Time);
	glUniform1i(U(m_FxShader, "u_Noise"), 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_Noise.id);
	DrawScreenQuad(fx.cx - fx.rx, fx.cy - fx.ry, fx.cx + fx.rx, fx.cy + fx.ry);
}

void Renderer::DrawGround(const GroundParams& p)
{
	Flush();
	const float W = (float)m_Width, H = (float)m_Height;

	glUseProgram(m_GroundShader);
	glUniform2f(U(m_GroundShader, "u_Screen"), W, H);
	glUniform2f(U(m_GroundShader, "u_Cam"), p.camX, p.camY);
	glUniform1f(U(m_GroundShader, "u_WorldSize"), p.worldSize);
	glUniform1f(U(m_GroundShader, "u_Time"), p.time);
	glUniform1f(U(m_GroundShader, "u_LayerBScale"), p.layerBScale);
	glUniform1f(U(m_GroundShader, "u_Wind"), p.wind);

	const Texture* texs[7] = { &p.mask, &p.grass, &p.dirt, &p.stone, &p.layerB, &p.sand, &p.noise };
	const char* names[7] = { "u_Mask", "u_Grass", "u_Dirt", "u_Stone", "u_LayerB", "u_Sand", "u_Noise" };
	for (int i = 0; i < 7; ++i)
	{
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, texs[i]->id);
		glUniform1i(U(m_GroundShader, names[i]), i);
	}
	glActiveTexture(GL_TEXTURE0);
	DrawScreenQuad(0.f, 0.f, W, H);
}

bool Renderer::SaveScreenshot(const std::string& path)
{
	Flush();
	EnsureGdiplus();
	std::vector<unsigned char> px((size_t)m_Width * m_Height * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadBuffer(GL_BACK);
	glReadPixels(0, 0, m_Width, m_Height, GL_BGRA, GL_UNSIGNED_BYTE, px.data());

	Gdiplus::Bitmap bmp(m_Width, m_Height, PixelFormat32bppARGB);
	Gdiplus::Rect rect(0, 0, m_Width, m_Height);
	Gdiplus::BitmapData data;
	bmp.LockBits(&rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &data);
	for (int y = 0; y < m_Height; ++y)
	{
		unsigned char* dst = static_cast<unsigned char*>(data.Scan0) + (size_t)y * data.Stride;
		const unsigned char* src = &px[(size_t)(m_Height - 1 - y) * m_Width * 4];
		memcpy(dst, src, (size_t)m_Width * 4);
		for (int x = 0; x < m_Width; ++x)
			dst[x * 4 + 3] = 255;
	}
	bmp.UnlockBits(&data);

	CLSID png;
	if (!GetEncoderClsid(L"image/png", &png))
		return false;
	return bmp.Save(Widen(path).c_str(), &png, nullptr) == Gdiplus::Ok;
}
