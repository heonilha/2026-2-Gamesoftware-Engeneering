#include "stdafx.h"
#include "Dialogue.h"

#include <fstream>
#include <iostream>
#include <sstream>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
	std::string Trim(const std::string& s)
	{
		const char* ws = " \t\r\n";
		const size_t b = s.find_first_not_of(ws);
		if (b == std::string::npos)
			return "";
		const size_t e = s.find_last_not_of(ws);
		return s.substr(b, e - b + 1);
	}

	std::wstring Utf8ToWide(const std::string& s)
	{
		if (s.empty())
			return L"";
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
		std::wstring w(n, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
		size_t pos = 0;
		while ((pos = w.find(L"\\n", pos)) != std::wstring::npos)
			w.replace(pos, 2, L"\n");
		return w;
	}

	std::vector<std::string> Split(const std::string& s, char sep)
	{
		std::vector<std::string> out;
		std::stringstream ss(s);
		std::string item;
		while (std::getline(ss, item, sep))
			out.push_back(Trim(item));
		return out;
	}
}

bool DialogueDB::Load(const std::string& path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		std::cout << "Dialogue file missing: " << path << "\n";
		return false;
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	std::string content = buffer.str();
	if (content.size() >= 3 && (unsigned char)content[0] == 0xEF && (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF)
		content = content.substr(3);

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
			const std::vector<std::string> parts = Split(value, '|');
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
