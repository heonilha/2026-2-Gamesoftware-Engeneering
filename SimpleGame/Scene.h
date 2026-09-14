#pragma once

#include "Context.h"

enum class SceneId { None, Title, Tutorial, Field, Quit };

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
