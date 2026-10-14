#include "stdafx.h"
#include "Game.h"

#include <chrono>
#include <cstdio>
#include <direct.h>
#include <iostream>

#include "FieldScene.h"
#include "SaveData.h"
#include "TextUtil.h"
#include "TitleScene.h"
#include "TutorialScene.h"
#include "Ui.h"

Game::Game(Renderer* renderer)
{
	m_Ctx.r = renderer;
	m_FontsOk = m_Ctx.CreateFonts();
	m_Seed = (uint32_t)std::chrono::high_resolution_clock::now().time_since_epoch().count();
	m_Cache.Begin();
	if (m_Cache.GetState() == AssetCache::State::Ready)
		OnAssetsReady();
}

Game::~Game() = default;

void Game::OnWindowClose()
{
	SaveProgress();
}

bool Game::InField() const
{
	return dynamic_cast<FieldScene*>(m_Scene.get()) != nullptr;
}

bool Game::InPlay() const
{
	if (InField())
		return true;
	return dynamic_cast<TutorialScene*>(m_Scene.get()) != nullptr && m_Ctx.player.tutorialDone;
}

// One continuous run: "new game" plays the village tutorial, whose mountain gate leads into
// the hunting field with the same character. The save is written from the field onward (and in
// the village once the tutorial is done); "continue" loads it into the village, replaying the
// tutorial first if the save predates finishing it.
void Game::SaveProgress()
{
	if (!m_SaveEnabled || !m_Ready || !InPlay())
		return;
	if (SaveData::Save(m_Ctx.player))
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
	m_Ready = true;
}

void Game::StartFirstScene()
{
	SceneId first = SceneId::Title;
	if (m_DebugScene >= 0 && m_DebugScene < 10)
		first = SceneId::Tutorial;
	else if (m_DebugScene >= 11)
		first = SceneId::Field;
	m_Scene = CreateScene(first);
	JsonWriter e = m_Ctx.monitor.BeginEvent("scene.enter");
	e.Field("scene", m_Scene->MonitorName());
	m_Ctx.monitor.Send(e);
	if (m_DebugScene >= 0)
	{
		m_FadeIn = 0.f;
		if (first == SceneId::Tutorial)
			m_Scene->SetupDebug(m_DebugScene);
		else if (first == SceneId::Field)
			m_Scene->SetupDebug(m_DebugScene - 10);
	}
}

std::unique_ptr<Scene> Game::CreateScene(SceneId id)
{
	switch (id)
	{
	case SceneId::Tutorial:
		m_Ctx.player.Reset();   // new game
		return std::make_unique<TutorialScene>(m_Ctx, false);
	case SceneId::Continue:
		if (!SaveData::Load(m_Ctx.player))
			m_Ctx.player.Reset();
		return std::make_unique<TutorialScene>(m_Ctx, m_Ctx.player.tutorialDone);
	case SceneId::Village:
		return std::make_unique<TutorialScene>(m_Ctx, m_Ctx.player.tutorialDone);
	case SceneId::Field:
		return std::make_unique<FieldScene>(m_Ctx, NextSeed());
	default:
		return std::make_unique<TitleScene>(m_Ctx, NextSeed());
	}
}

void Game::Update(float dt)
{
	m_Ctx.input.Poll();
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
		StartFirstScene();   // deferred so a debug scene set after construction is honoured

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
