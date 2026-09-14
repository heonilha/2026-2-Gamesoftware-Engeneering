#include "stdafx.h"
#include "Dialogue.h"

#include <cstdlib>
#include <iostream>
#include <sstream>

#include "TextUtil.h"

using TextUtil::Trim;
using TextUtil::Utf8ToWide;

bool DialogueDB::Load(const std::string& path)
{
	bool ok = false;
	const std::string content = TextUtil::ReadUtf8File(path, &ok);
	if (!ok)
	{
		std::cout << "Dialogue file missing: " << path << "\n";
		return false;
	}

	std::stringstream lines(content);
	std::string raw;
	DialogueNode* cur = nullptr;
	while (std::getline(lines, raw))
	{
		const std::string line = Trim(raw);
		if (line.empty() || line[0] == '#')
			continue;
		if (line.front() == '[' && line.back() == ']')
		{
			const std::string id = line.substr(1, line.size() - 2);
			cur = &m_Nodes[id];
			cur->id = id;
			continue;
		}
		if (!cur)
			continue;
		const size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		const std::string key = Trim(line.substr(0, colon));
		const std::string value = Trim(line.substr(colon + 1));
		if (key == "speaker")
			cur->speaker = value;
		else if (key == "face")
			cur->face = value;
		else if (key == "text")
			cur->text = Utf8ToWide(value);
		else if (key == "next")
			cur->next = value;
		else if (key == "memory")
			cur->memory = Utf8ToWide(value);
		else if (key == "action")
			cur->actions.push_back(value);
		else if (key == "choice")
		{
			const std::vector<std::string> parts = TextUtil::Split(value, '|');
			if (parts.size() == 4)
			{
				DialogueChoice c;
				c.tone = parts[0];
				c.affinity = std::atoi(parts[1].c_str());
				c.text = Utf8ToWide(parts[2]);
				c.next = parts[3];
				cur->choices.push_back(c);
			}
		}
	}
	return true;
}

const DialogueNode* DialogueDB::Find(const std::string& id) const
{
	auto it = m_Nodes.find(id);
	return it == m_Nodes.end() ? nullptr : &it->second;
}
