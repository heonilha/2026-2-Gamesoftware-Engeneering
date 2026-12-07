#include "stdafx.h"
#include "WorldGate.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <iostream>
#include <sstream>

#include "TextUtil.h"

namespace
{
	std::string Trim(const std::string& s)
	{
		const size_t a = s.find_first_not_of(" \t\r\n");
		if (a == std::string::npos)
			return std::string();
		const size_t b = s.find_last_not_of(" \t\r\n");
		return s.substr(a, b - a + 1);
	}

	std::string FullPath(const std::string& rel)
	{
		char buf[MAX_PATH * 2];
		const DWORD n = GetFullPathNameA(rel.c_str(), (DWORD)sizeof(buf), buf, nullptr);
		return n > 0 && n < sizeof(buf) ? std::string(buf) : rel;
	}
}

std::vector<WorldEntry> WorldGate::Load(const std::string& path, const std::string& selfId)
{
	std::vector<WorldEntry> out;
	bool ok = false;
	const std::string text = TextUtil::ReadUtf8File(path, &ok);
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line))
	{
		line = Trim(line);
		if (line.empty() || line[0] == '#')
			continue;
		std::vector<std::string> f;
		std::istringstream ls(line);
		std::string part;
		while (std::getline(ls, part, '|'))
			f.push_back(Trim(part));
		if (f.empty() || f[0].find(':') == std::string::npos)
			continue;   // ids are always namespaced
		f.resize(6);
		WorldEntry w;
		w.id = f[0];
		w.name = TextUtil::Utf8ToWide(f[1].empty() ? f[0] : f[1]);
		w.author = TextUtil::Utf8ToWide(f[2]);
		w.exe = f[3];
		w.description = TextUtil::Utf8ToWide(f[4]);
		w.workDir = f[5];
		w.here = w.id == selfId;
		w.available = !w.here && !w.exe.empty() && GetFileAttributesA(w.exe.c_str()) != INVALID_FILE_ATTRIBUTES;
		out.push_back(w);
	}
	if (out.empty() || !out.front().here)
	{
		// this world is always listed first, even with a missing or empty registry
		WorldEntry self;
		self.id = selfId;
		self.name = L"햇살마을";
		self.here = true;
		for (size_t i = 0; i < out.size(); ++i)
			if (out[i].here)
			{
				self = out[i];
				out.erase(out.begin() + i);
				break;
			}
		out.insert(out.begin(), self);
	}
	return out;
}

bool WorldGate::Launch(const WorldEntry& w, const std::string& fromId)
{
	if (!w.available)
		return false;
	const std::string exe = FullPath(w.exe);
	std::string dir = exe;
	const size_t slash = dir.find_last_of("\\/");
	dir = slash == std::string::npos ? std::string(".") : dir.substr(0, slash);
	if (!w.workDir.empty())
		dir = FullPath(w.workDir);
	std::string cmd = "\"" + exe + "\" --from " + fromId + " --save \"" + FullPath("save/save.json") + "\"";
	STARTUPINFOA si = {};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi = {};
	std::vector<char> buf(cmd.begin(), cmd.end());
	buf.push_back('\0');
	if (!CreateProcessA(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
	{
		std::cout << "WorldGate: could not start " << exe << " (" << GetLastError() << ")\n";
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}
