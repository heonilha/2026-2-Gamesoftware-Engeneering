#include "stdafx.h"
#include "Game.h"

#include <chrono>
#include <cstdio>
#include <direct.h>
#include <iostream>

#include "SaveData.h"
#include "TextUtil.h"
#include "TitleScene.h"
#include "Ui.h"
#include "WorldScene.h"

Game::Game(Renderer* renderer)
{
	m_Ctx.r = renderer;
	m_FontsOk = m_Ctx.CreateFonts();
	m_Seed = (uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count();
	m_Cache.Begin();
	if (m_Cache.GetState() == AssetCache::State::Ready)
		OnAssetsReady();
}

Game::~Game()
{
	if (m_Ctx.worldReady)
		m_Ctx.world.Release(m_Ctx.r);
}

void Game::OnWindowClose()
{
	SaveProgress();
	FinishTape();
}

void Game::ConfigureRecord(const std::string& path, int scene)
{
	m_RecordPath = path;
	SetDebugScene(scene == 10 ? 0 : std::max(0, scene), 0, false);   // straight into a new game, no saves
}

bool Game::ConfigureReplay(const std::string& path)
{
	if (!m_Tape.LoadReplay(path))
		return false;
	SetDebugScene(m_Tape.StartScene(), 0, false);
	return true;
}

InputTape::Checkpoint Game::MakeCheckpoint() const
{
	InputTape::Checkpoint cp;
	cp.tick = m_Tick;
	cp.total = m_Scene ? m_Scene->StateHash(&cp.parts) : 0;
	return cp;
}

void Game::FinishTape()
{
	if (!m_Tape.Active() || m_Tape.Finished())
		return;
	if (m_Tick % InputTape::CHECK_EVERY != 0)
		m_Tape.Check(MakeCheckpoint());   // the last partial stretch is checked too
	m_Tape.Finish(m_Tick);
	if (m_Tape.GetMode() == InputTape::Mode::Replay)
		m_ExitCode = m_Tape.Passed() ? 0 : 2;
}

bool Game::InPlay() const
{
	return dynamic_cast<WorldScene*>(m_Scene.get()) != nullptr;
}

// One continuous open world: "new game" starts in front of the hub's village hall, "continue"
// loads the saved character there. The save is written on the way out and every 30 seconds.
void Game::SaveProgress()
{
	if (!m_SaveEnabled || !m_Ready || !InPlay())
		return;
	// one file: the shared character plus this world's block (other worlds' blocks are kept)
	const WorldScene* world = dynamic_cast<const WorldScene*>(m_Scene.get());
	const Json block = world ? world->SaveWorld() : Json();
	if (SaveData::Save(m_Ctx.player, world ? world->WorldKey() : std::string(), world ? &block : nullptr))
	{
		JsonWriter e = m_Ctx.monitor.BeginEvent("save.write");
		e.Field("level", m_Ctx.player.level);
		m_Ctx.monitor.Send(e);
	}
	m_AutoSaveT = 0.f;
}

uint32_t Game::NextSeed()
{
	if (m_HasSeed)
		return m_Seed;
	m_Seed = m_Seed * 1664525u + 1013904223u;
	return m_Seed;
}

void Game::SetDebugScene(int scene, uint32_t seed, bool hasSeed)
{
	m_DebugScene = scene;
	m_HasSeed = hasSeed;
	if (scene >= 0)
		m_SaveEnabled = false;
	if (hasSeed)
		m_Seed = seed;
}

void Game::ConfigureMonitor(const std::string& host, int port, const std::string& worldId)
{
	m_Ctx.monitor.Configure(host, port, worldId, L"햇살마을");
}

void Game::SendSnapshot()
{
	MonitorClient& mon = m_Ctx.monitor;
	const PlayerProgress& p = m_Ctx.player;
	const DerivedStats st = p.Stats();
	JsonWriter w = mon.Begin("snapshot");
	w.Field("scene", m_Scene ? m_Scene->MonitorName() : "loading");
	w.Key("player").BeginObject()
		.Field("level", p.level)
		.Field("exp", p.exp)
		.Field("exp_next", ExpToNext(p.level))
		.Field("points", p.points)
		.Field("gold", p.gold)
		.Field("hp", (double)p.hp)
		.Field("max_hp", st.maxHp)
		.Field("attack", st.attack)
		.EndObject();
	w.Key("zones").BeginArray();
	if (m_Scene)
		m_Scene->ReportZones(w);
	w.EndArray();
	mon.Send(w);
}

void Game::OnAssetsReady()
{
	if (!m_Ctx.LoadAssets())
		std::cout << "Some assets failed to load. Run from the SimpleGame folder (Assets/, Shaders/).\n";
	if (!m_Ctx.BuildWorld())
		std::cout << "World data failed to load (Assets/data/world.txt, rumors.txt)." << std::endl;
	m_Ready = true;
}

void Game::StartFirstScene()
{
	// --scene 10 is the title, every other number a scripted moment in the world
	SceneId first = SceneId::Title;
	if (m_DebugScene >= 0 && m_DebugScene != 10)
		first = SceneId::NewGame;
	m_Scene = CreateScene(first);
	if (!m_RecordPath.empty())
		m_Tape.StartRecord(m_RecordPath, m_Ctx.layout.seed, m_DebugScene);
	if (Replaying())
		m_Tape.SetWorldSeed(m_Ctx.layout.seed);
	// seed 0 = a scripted tape that has not been sealed yet: it runs in whatever world this is
	if (Replaying() && m_Tape.Seed() != 0 && m_Tape.Seed() != m_Ctx.layout.seed)
		std::cout << "replay: WARNING - recorded in world seed " << m_Tape.Seed() << ", this world is " << m_Ctx.layout.seed << "\n";
	JsonWriter e = m_Ctx.monitor.BeginEvent("scene.enter");
	e.Field("scene", m_Scene->MonitorName());
	m_Ctx.monitor.Send(e);
	if (m_DebugScene >= 0)
	{
		m_FadeIn = 0.f;
		if (first != SceneId::Title)
			m_Scene->SetupDebug(m_DebugScene);
	}
}

std::unique_ptr<Scene> Game::CreateScene(SceneId id)
{
	switch (id)
	{
	case SceneId::NewGame:
		m_Ctx.player.Reset();
		return std::make_unique<WorldScene>(m_Ctx, true);
	case SceneId::Continue:
		if (!SaveData::Load(m_Ctx.player))
			m_Ctx.player.Reset();
		return std::make_unique<WorldScene>(m_Ctx, false);
	case SceneId::Village:
	case SceneId::Field:
		return std::make_unique<WorldScene>(m_Ctx, false);
	default:
		return std::make_unique<TitleScene>(m_Ctx, NextSeed());
	}
}

void Game::Update(float dt)
{
	// Ticks are counted from the first update a scene runs: asset loading takes a different
	// number of frames every run, the simulation after it must not.
	const bool ticking = m_Ready && m_Scene;
	if (ticking && Replaying())
	{
		const Input::Frame f = m_Tape.FrameAt(m_Tick);
		m_Ctx.input.Poll(&f);
	}
	else
		m_Ctx.input.Poll();
	if (ticking && m_Tape.GetMode() == InputTape::Mode::Record)
		m_Tape.Record(m_Tick, m_Ctx.input.Capture());
	m_Ctx.time += dt;
	m_Ctx.r->SetTime(m_Ctx.time);

	if (m_Ctx.input.Pressed(Input::Screenshot))
	{
		_mkdir("screenshots");
		char buf[64];
		sprintf_s(buf, "screenshots/shot_%03d.png", m_ShotIndex++);
		m_ScreenshotPath = buf;
	}

	if (!m_Ready)
	{
		m_Cache.Poll();
		if (m_Cache.GetState() == AssetCache::State::Ready)
			OnAssetsReady();
		return;
	}

	if (!m_Scene)
	{
		StartFirstScene();   // deferred so a debug scene set after construction is honoured
		return;              // the first simulated tick is the next one
	}

	if (m_Pending == SceneId::None)
	{
		m_Scene->Update(dt);
		const SceneId request = m_Scene->TakeRequest();
		if (request != SceneId::None)
		{
			m_Pending = request;
			m_FadeOut = 0.f;
		}
	}
	else
	{
		m_FadeOut += dt / 0.45f;
		if (m_FadeOut >= 1.f)
		{
			SaveProgress();   // leaving the field or village
			if (m_Pending == SceneId::Quit)
			{
				m_Scene->BeforeQuit();
				m_Quit = true;
				return;
			}
			m_Scene.reset();
			m_Scene = CreateScene(m_Pending);
			JsonWriter e = m_Ctx.monitor.BeginEvent("scene.enter");
			e.Field("scene", m_Scene->MonitorName());
			m_Ctx.monitor.Send(e);
			SaveProgress();   // arriving in the field creates the save right away
			m_Pending = SceneId::None;
			m_FadeOut = 0.f;
			m_FadeIn = 1.f;
		}
	}
	m_FadeIn = std::max(0.f, m_FadeIn - dt / 0.6f);

	if (InPlay() && (m_AutoSaveT += dt) >= 30.f)
		SaveProgress();

	if (m_Tape.Active() && !m_Tape.Finished())
	{
		++m_Tick;
		if (m_Tick % InputTape::CHECK_EVERY == 0)
			m_Tape.Check(MakeCheckpoint());
		if (Replaying() && m_Tick >= m_Tape.EndTick())
		{
			FinishTape();
			m_Quit = true;
		}
	}

	m_Ctx.monitor.Update(dt);
	if (m_Ctx.monitor.SnapshotDue())
		SendSnapshot();
}

void Game::Render()
{
	Renderer* r = m_Ctx.r;
	if (!m_Ready || !m_Scene)
		DrawLoading();
	else
	{
		m_Scene->Render();
		const float fade = std::max(Ui::EaseOut(m_FadeOut), m_FadeIn);
		if (fade > 0.f)
			r->DrawRect(0.f, 0.f, (float)r->Width(), (float)r->Height(), Color(0.02f, 0.02f, 0.04f, fade));
		r->Flush();
	}

	if (!m_ScreenshotPath.empty())
	{
		r->SaveScreenshot(m_ScreenshotPath);
		m_ScreenshotPath.clear();
	}
}

void Game::DrawLoading()
{
	Renderer* r = m_Ctx.r;
	const float W = (float)r->Width(), H = (float)r->Height();
	r->BeginFrame(Color(0.07f, 0.08f, 0.12f));
	PanelStyle bg;
	bg.radius = 0.f;
	bg.fillTop = Color::Rgb(40, 52, 72);
	bg.fillBottom = Color::Rgb(18, 20, 30);
	bg.shadow.a = 0.f;
	r->DrawPanel(0.f, 0.f, W, H, bg);
	if (!m_FontsOk)
		return;

	const std::wstring title = L"햇살마을";
	m_Ctx.huge.Draw(title, W * 0.5f - m_Ctx.huge.Measure(title) * 0.5f, H * 0.28f, Ui::GOLD);

	if (m_Cache.GetState() == AssetCache::State::Failed)
	{
		const std::wstring msg = L"에셋을 준비하지 못했습니다";
		m_Ctx.textBold.Draw(msg, W * 0.5f - m_Ctx.textBold.Measure(msg) * 0.5f, H * 0.55f, Ui::INK);
		const std::wstring err = TextUtil::Utf8ToWide(m_Cache.Error());
		m_Ctx.small.Draw(err, W * 0.5f - m_Ctx.small.Measure(err) * 0.5f, H * 0.55f + 40.f, Color(0.9f, 0.6f, 0.6f));
		r->Flush();
		return;
	}

	if (m_Cache.GetState() != AssetCache::State::Building)
	{
		r->Flush();
		return;
	}
	const std::wstring head = m_Cache.Reason() == "missing" ? L"처음 실행: 캐릭터와 몬스터 모델을 생성하는 중" : L"변경된 모델 데이터를 다시 생성하는 중";
	m_Ctx.textBold.Draw(head, W * 0.5f - m_Ctx.textBold.Measure(head) * 0.5f, H * 0.54f, Ui::INK);
	const float bw = 560.f;
	Ui::Bar(r, W * 0.5f - bw * 0.5f, H * 0.54f + 44.f, bw, 18.f, m_Cache.Progress(), Ui::Lighten(Ui::GOLD, 0.2f), Color::Rgb(214, 150, 60));
	wchar_t buf[128];
	swprintf_s(buf, L"%d / %d   %hs", m_Cache.Done(), m_Cache.Total(), m_Cache.CurrentItem().c_str());
	m_Ctx.small.Draw(buf, W * 0.5f - m_Ctx.small.Measure(buf) * 0.5f, H * 0.54f + 72.f, Color(0.75f, 0.75f, 0.8f));
	const std::wstring note = L"생성된 모델은 캐시에 저장되어 다음 실행부터는 바로 불러옵니다";
	m_Ctx.small.Draw(note, W * 0.5f - m_Ctx.small.Measure(note) * 0.5f, H - 70.f, Color(0.6f, 0.62f, 0.7f));
	r->Flush();
}
