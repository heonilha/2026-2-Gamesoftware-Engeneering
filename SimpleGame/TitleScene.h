#pragma once

#include <cstdint>

#include "Scene.h"
#include "World.h"
#include "WorldView.h"

// Title menu drawn over a slowly orbiting camera above a freshly generated hunting field.
class TitleScene : public Scene
{
public:
	TitleScene(GameContext& ctx, uint32_t seed);
	~TitleScene() override;

	void Update(float dt) override;
	void Render() override;
	const char* MonitorName() const override { return "title"; }

private:
	World m_World;
	FieldLayout m_Layout;
	Camera m_Cam;
	float m_T = 0.f;
	int m_Selected = 0;
	float m_SelectT = 0.f;
};
