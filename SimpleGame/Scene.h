#pragma once

#include "Context.h"

// NewGame starts fresh in the village; Field and Village move the same character between the
// village and the hunting field; Continue loads the save into the village.
enum class SceneId { None, Title, NewGame, Village, Field, Continue, Quit };

// A game screen (title, village, hunting field). Scenes never switch themselves;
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
