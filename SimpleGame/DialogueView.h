#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Context.h"

// Named characters with an authored voice: dialogue name plate, short name and portrait.
struct SpeakerInfo
{
	const char* id;
	const wchar_t* name;
	const wchar_t* shortName;
	const char* portrait;   // "" when the character has no portrait
	Color plate;
};

const SpeakerInfo* FindSpeaker(const std::string& id);

// The dialogue box (typewriter text, portrait, tone choices). Plays authored nodes from
// Assets/dialogue.txt for special NPCs and one-off lines (gossip, small talk) for everyone else.
// The scene reacts to what is shown through the callbacks.
class DialogueView
{
public:
	explicit DialogueView(GameContext& ctx) : m_Ctx(ctx) {}

	void Start(const std::string& nodeId);
	// A single line spoken by anyone; `speaker` may be a special NPC id (portrait) or empty.
	// `next` continues into an authored node afterwards.
	void StartLine(const std::string& speaker, const std::wstring& name, const Color& plate, const std::string& face,
		const std::wstring& text, const std::string& next = "");
	void StartNode(const DialogueNode& node, const std::wstring& name = L"", const Color& plate = Color());
	bool Active() const { return m_Node != nullptr; }
	void Close();
	void Update(float dt);
	void Draw();

	std::function<void(const DialogueNode&)> onShow;       // memory lines, actions
	std::function<void(const DialogueChoice&)> onChoose;   // affinity, tone

private:
	void Show(const DialogueNode* node);
	float TextX(bool portrait) const { return 48.f + (portrait ? 330.f : 44.f); }
	float TextWidth(bool portrait) const;

	GameContext& m_Ctx;
	const DialogueNode* m_Node = nullptr;
	DialogueNode m_Line;            // storage for StartLine
	std::wstring m_Name;            // plate text when the speaker has no SpeakerInfo
	Color m_Plate = Color::Rgb(96, 110, 140);
	std::vector<std::wstring> m_Lines;
	float m_Reveal = 0.f;
	int m_Total = 0;
	int m_Choice = 0;
	float m_ChoiceAnim = 0.f;
	float m_ChoiceShowT = 0.f;
	float m_PortraitT = 0.f;
	std::string m_PortraitKey;
	float m_NodeT = 0.f;
	float m_BoxT = 0.f;
	float m_Time = 0.f;
	bool m_Redirected = false;
};
