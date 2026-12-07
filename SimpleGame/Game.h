#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "AssetCache.h"
#include "Context.h"
#include "Replay.h"
#include "Scene.h"

// Owns the shared context and the active scene. On startup it makes sure generated assets
// are present and up to date (running the cached generator behind a loading screen when not),
// then drives scene transitions with a fade.
class Game
{
public:
	explicit Game(Renderer* renderer);
	~Game();

	void Update(float dt);
	void Render();

	bool IsBusy() const { return !m_Ready; }   // still generating/loading assets
	bool WantsQuit() const { return m_Quit; }
	void OnWindowClose();   // saves the character if the window is closed while hunting
	void SetInputEnabled(bool enabled) { m_Ctx.input.SetEnabled(enabled); }
	void SetArrivedFrom(const std::string& worldId) { m_Ctx.arrivedFrom = worldId; }
	// Scripted scene for --shot captures: 10 title, any other number a moment in the world (WorldScene::SetupDebug).
	void SetDebugScene(int scene, uint32_t seed, bool hasSeed);
	void RequestScreenshot(const std::string& path) { m_ScreenshotPath = path; }
	// Live state feed to the monitoring server (Tools/monitor). Off unless configured.
	void ConfigureMonitor(const std::string& host, int port, const std::string& worldId);
	// Deterministic input record/replay (Replay.h). Both start a new game directly in the world
	// (scene 0, or a debug scene) with saving off so the run is reproducible.
	void ConfigureRecord(const std::string& path, int scene);
	bool ConfigureReplay(const std::string& path);
	bool Replaying() const { return m_Tape.GetMode() == InputTape::Mode::Replay; }
	int ExitCode() const { return m_ExitCode; }

private:
	void OnAssetsReady();
	void StartFirstScene();
	std::unique_ptr<Scene> CreateScene(SceneId id);
	void DrawLoading();
	void SendSnapshot();
	bool InPlay() const;    // a scene whose player state is worth saving
	void SaveProgress();
	uint32_t NextSeed();
	InputTape::Checkpoint MakeCheckpoint() const;
	void FinishTape();

	GameContext m_Ctx;
	AssetCache m_Cache;
	std::unique_ptr<Scene> m_Scene;
	SceneId m_Pending = SceneId::None;
	float m_FadeOut = 0.f;
	float m_FadeIn = 1.f;
	bool m_Ready = false;
	bool m_Quit = false;
	bool m_FontsOk = false;
	bool m_SaveEnabled = true;   // off for scripted --shot captures
	float m_AutoSaveT = 0.f;

	int m_DebugScene = -1;
	uint32_t m_Seed = 0;
	bool m_HasSeed = false;

	InputTape m_Tape;
	std::string m_RecordPath;
	int m_Tick = 0;           // fixed updates since the first scene started (record/replay clock)
	int m_ExitCode = 0;

	std::string m_ScreenshotPath;
	int m_ShotIndex = 0;
};
