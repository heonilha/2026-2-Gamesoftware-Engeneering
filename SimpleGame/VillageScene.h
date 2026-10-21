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

	bool resident = false;          // named neighbour with a first-meeting greeting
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

// Haetsal village, the hub between hunts: walk around, talk to the neighbours (each
// remembers the tone of your first greeting), and take the mountain gate to the hunting
// field. A new game starts at the bus stop; coming back from the field starts at the gate.
class VillageScene : public Scene
{
public:
	VillageScene(GameContext& ctx, bool atGate);
	~VillageScene() override;

	void Update(float dt) override;
	void Render() override;
	void SetupDebug(int scene) override;
	const char* MonitorName() const override { return "village"; }
	void ReportZones(JsonWriter& w) const override;

private:
	enum class Mode { Explore, Dialogue };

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
	void PushToast(const std::wstring& text, const Color& accent, bool heart);

	void WorldToScreen(float wx, float wy, float& sx, float& sy) const;
	void DrawWorld();
	void DrawCharacter(const Character& c, float sx, float sy);
	void DrawWorldUi();
	void DrawParticles();
	void DrawOverlays();
	void DrawTitle();
	void DrawMinimap();
	void DrawControls();
	void DrawDialogue();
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
	const Sprite* m_MarkGate = nullptr;
	const Sprite* m_Heart = nullptr;

	std::mt19937 m_Rng;

	std::vector<Character> m_Chars; // [0] is the player
	Mode m_Mode = Mode::Explore;
	int m_GreetedCount = 0;

	float m_Time = 0.f;
	float m_Fade = 1.f;
	float m_TitleT = 0.f;
	float m_ExploreT = 0.f;

	DialogueState m_Dlg;
	Ui::ToastList m_Toasts;
	std::vector<Particle> m_Particles;
};
