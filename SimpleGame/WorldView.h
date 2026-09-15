#pragma once

#include <functional>
#include <vector>

#include "Context.h"
#include "World.h"

enum class Facing { Down, Up, Left, Right };

// All animation frames of one character, loaded by name from the atlas
// ("<id>_<view>_idle_<k>", "<id>_<view>_walk_<k>", "<id>_attack_<view>_<k>").
struct CharacterSprites
{
	static const int IDLE = 4;
	static const int WALK = 8;
	static const int ATTACK = 5;
	static constexpr float WALK_FPS = 18.f;   // one stride cycle every ~0.44 s
	static constexpr float IDLE_FPS = 2.6f;   // slow breathing

	const Sprite* idle[3][IDLE] = {};
	const Sprite* walk[3][WALK] = {};
	const Sprite* attack[3][ATTACK] = {};

	void Load(const Atlas& atlas, const std::string& id, bool withAttack);
	// moving: walk cycle driven by walkT; standing: breathing driven by idleT
	const Sprite* Pick(Facing f, bool moving, float walkT, float idleT) const;
	// progress: 0..1 through the swing
	const Sprite* Attack(Facing f, float progress) const;
};

struct Camera
{
	float x = 0.f, y = 0.f;         // iso pixel position at the screen center
	float shakeX = 0.f, shakeY = 0.f;
};

// Isometric projection, terrain and depth-sorted world drawing shared by all scenes.
namespace WorldView
{
	const float HW = 32.f;   // iso tile half width (px)
	const float HH = 16.f;   // iso tile half height (px)

	void ToScreen(const Renderer* r, const Camera& c, float wx, float wy, float& sx, float& sy);
	// A screen-space offset converted into world axes (not normalized).
	void ScreenDeltaToWorld(float dx, float dy, float& wx, float& wy);
	void WorldDeltaToScreen(float wx, float wy, float& dx, float& dy);
	Facing FacingFromScreen(float sx, float sy);
	int ViewIndex(Facing f);
	void Follow(Camera& c, float wx, float wy, float dt, bool snap, float lift = 36.f);

	void DrawGround(GameContext& ctx, const World& w, const Camera& c, const Texture& layerB, float layerBScale);

	// Anything that is not a static world object (characters, monsters, drops...).
	struct Actor
	{
		float wx = 0.f, wy = 0.f;
		float depthBias = 0.f;
		std::function<void(float sx, float sy)> draw;
		std::function<void(float sx, float sy)> shadow; // drawn before every upright sprite
		bool seeThroughSource = false; // objects covering this actor become translucent
		float seeHalfWidth = 24.f;     // covered area above the anchor (px)
		float seeHeight = 100.f;
	};

	// afterDecals runs after flat ground decals and before any upright sprite (ground effects).
	void DrawWorld(GameContext& ctx, const World& w, const Camera& c, std::vector<Actor>& actors, const Color& tint,
		const std::function<void()>& afterDecals = nullptr);
	// Procedural campfire: warm ground light, shader flame and a few embers (sx, sy = fire pit center).
	void DrawCampfireFlame(GameContext& ctx, float sx, float sy);
}
