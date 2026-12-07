#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Context.h"

// NewGame starts fresh in the open world; Continue loads the save into it. Village and Field are
// kept as aliases of the world (everything is one map now).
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
	// Determinism check (Replay.h): a hash of the simulated state, optionally split into named
	// parts so a mismatch can say what drifted. Must not depend on rendering or wall-clock time.
	virtual uint64_t StateHash(std::vector<std::pair<std::string, uint64_t>>* parts) const { (void)parts; return 0; }

	// the game is closing (after the last save): a world change starts the other exe here
	virtual void BeforeQuit() {}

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
