#pragma once

#include <string>
#include <unordered_map>
#include <vector>

struct DialogueChoice
{
	std::string tone;       // friendly / polite / cold / deny / admit / blame / spread / shop / talk / close
	int affinity = 0;
	std::wstring text;
	std::string next;
	std::string action;     // optional dynamic handler tag in WorldScene
};

struct DialogueNode
{
	std::string id;
	std::string speaker;    // character id, or "narration"
	std::string face = "normal";
	std::wstring text;
	std::string next;
	std::wstring memory;    // remembered by the speaker once this line is shown
	std::vector<DialogueChoice> choices;
	std::vector<std::string> actions;
};

// Data-driven dialogue graph loaded from Assets/dialogue.txt (UTF-8).
class DialogueDB
{
public:
	bool Load(const std::string& path);
	const DialogueNode* Find(const std::string& id) const;

private:
	std::unordered_map<std::string, DialogueNode> m_Nodes;
};
