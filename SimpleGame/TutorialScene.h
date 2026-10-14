#pragma once

#include <random>
#include <string>
#include <vector>

#include "Scene.h"
#include "Ui.h"
#include "World.h"
#include "WorldView.h"

struct Character
{
	std::string id;
	float x = 0.f, y = 0.f;
	Facing facing = Facing::Down;
	Facing homeFacing = Facing::Down;
	bool moving = false;
	float animTime = 0.f;
	CharacterSprites sprites;

	bool questTarget = false;
	bool ambient = false;
	int road = -1;
	int roadIndex = 0;
	int roadDir = 1;
	float idle = 0.f;
	int barkIndex = 0;

	// relationship memory: how this neighbour feels about / remembers the player
	int affinity = 0;
	bool greeted = false;
	std::string tone;
	std::vector<std::wstring> memories;
};

// 5-minute tutorial: arrive by bus, greet the village head, meet three neighbours
// (each remembers the tone of your first greeting), report back, then head to the
// mountain gate that leads to the hunting field. Constructed with returning = true once the
// tutorial is done, the same village is a free hub: everyone already met, player at the gate.
class TutorialScene : public Scene
{
public:
	TutorialScene(GameContext& ctx, bool returning);
	~TutorialScene() override;

	void Update(float dt) override;
	void Render() override;
	void SetupDebug(int scene) override;
	const char* MonitorName() const override { return "village"; }
	void ReportZones(JsonWriter& w) const override;

private:
	enum class Mode { Explore, Dialogue, Summary };

	struct Particle
	{
		float x, y, vx, vy, phase, size;
		Color color;
	};

	struct DialogueState
	{
		const DialogueNode* node = nullptr;
		int npc = -1;
		std::wstring text;
		std::vector<std::wstring> lines;
		float reveal = 0.f;
		int total = 0;
		int choice = 0;
		float choiceAnim = 0.f;
		float choiceShowT = 0.f;
		float portraitT = 0.f;
		std::string portraitKey;
		float nodeT = 0.f;
		float boxT = 0.f;
	};

	int AddCharacter(const std::string& id, float x, float y, Facing f);
	int FindCharacter(const std::string& id) const;
	float Rand01();

	void UpdatePlayer(float dt);
	void UpdateNpcs(float dt);
	void UpdateCamera(float dt, bool snap);
	void UpdateParticles(float dt, float dcx, float dcy);
	void MoveCharacter(Character& c, float dx, float dy);
	bool HitsCharacter(const Character& self, float x, float y) const;
	int NearestTalkable() const;
	bool NearGate() const;

	void StartTalk(int npc);
	void StartDialogue(const std::string& nodeId, int npc);
	void ShowNode(const DialogueNode* node);
	void UpdateDialogue(float dt);
	void EndDialogue();
	void Choose(const DialogueChoice& c);
	void RunAction(const std::string& action, int npc);
	void RunActionImpl(const std::string& action, int npc);
	std::wstring BuildSummary() const;
	void PushToast(const std::wstring& text, const Color& accent, bool heart);

	void WorldToScreen(float wx, float wy, float& sx, float& sy) const;
	void DrawWorld();
	void DrawCharacter(const Character& c, float sx, float sy);
	void DrawWorldUi();
	void DrawParticles();
	void DrawOverlays();
	void DrawTitle();
	void DrawObjectives();
	void DrawMinimap();
	void DrawControls();
	void DrawDialogue();
	void DrawSummary();
	float DialogueTextX(bool portrait) const;
	float DialogueTextWidth(bool portrait) const;

	Renderer* m_R = nullptr;
	Atlas& m_Atlas;
	Atlas& m_Portraits;
	DialogueDB& m_Dialogues;
	Input& m_Input;
	Font& m_Text;
	Font& m_TextBold;
	Font& m_Small;
	Font& m_SmallBold;
	Font& m_Title;
	Texture& m_Dot;

	World m_World;
	Camera m_Cam;
	const Sprite* m_Shadow = nullptr;
	const Sprite* m_MarkQuest = nullptr;
	const Sprite* m_MarkReturn = nullptr;
	const Sprite* m_Heart = nullptr;
	const Sprite* m_HeartEmpty = nullptr;

	std::mt19937 m_Rng;

	std::vector<Character> m_Chars; // [0] is the player
	Mode m_Mode = Mode::Explore;
	int m_Stage = 0;                // 0 meet head, 1 greet neighbours, 2 report back, 3 go to the mountain gate
	int m_GreetedCount = 0;
	bool m_Returning = false;       // back from the field after the tutorial

	float m_Time = 0.f;
	float m_Fade = 1.f;
	float m_IntroDelay = 0.9f;
	bool m_IntroStarted = false;
	float m_TitleT = -1.f;
	float m_ExploreT = 0.f;

	DialogueState m_Dlg;
	bool m_PendingSummary = false;
	float m_SummaryT = 0.f;
	Ui::ToastList m_Toasts;
	std::vector<Particle> m_Particles;
};
