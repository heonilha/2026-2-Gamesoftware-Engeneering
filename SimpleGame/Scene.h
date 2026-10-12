#pragma once

#include "Context.h"

// Continue: hunting field with the saved character instead of a fresh level-1 one.
enum class SceneId { None, Title, Tutorial, Field, Continue, Quit };

// A game screen (title, tutorial village, hunting field). Scenes never switch themselves;
// they request the next scene and Game performs the fade transition.
class Scene
{
public:
	explicit Scene(GameContext& ctx) : m_Ctx(ctx) {}
	virtual ~Scene() = default;

	virtual void Update(float dt) = 0;
	virtual void Render() = 0;
	virtual void SetupDebug(int scene) { (void)scene; }
	// Monitoring: short scene name and the zones (village, field...) this scene simulates,
	// each written as one JSON object into an already open array.
	virtual const char* MonitorName() const = 0;
	virtual void ReportZones(JsonWriter& w) const { (void)w; }

	SceneId TakeRequest()
	{
		const SceneId r = m_Request;
		m_Request = SceneId::None;
		return r;
	}

protected:
	GameContext& m_Ctx;
	SceneId m_Request = SceneId::None;
};
