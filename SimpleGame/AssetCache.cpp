#include "stdafx.h"
#include "AssetCache.h"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "TextUtil.h"

namespace
{
	const char* GENERATOR_DIR = "../Tools/asset_gen";
	const char* ASSET_DIR = "./Assets/";
	const char* REQUIRED[] = {
		"atlas.png", "atlas.txt", "portraits.png", "portraits.txt", "manifest.txt",
		"tex_grass.png", "tex_dirt.png", "tex_stone.png", "tex_farm.png", "tex_sand.png", "tex_forest.png", "tex_noise.png",
	};

	bool FileExists(const std::string& path)
	{
		const DWORD attr = GetFileAttributesA(path.c_str());
		return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
	}

	bool DirExists(const std::string& path)
	{
		const DWORD attr = GetFileAttributesA(path.c_str());
		return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
	}

	bool AnyRequiredMissing()
	{
		for (const char* f : REQUIRED)
			if (!FileExists(std::string(ASSET_DIR) + f))
				return true;
		return false;
	}
}

AssetCache::~AssetCache()
{
	if (m_Process)
		TerminateProcess(static_cast<HANDLE>(m_Process), 1);
	Close();
}

std::string AssetCache::ComputeSourceHash(const std::string& dir)
{
	// Must match source_hash() in Tools/asset_gen/build.py: FNV-1a 64 over "name\0content\0"
	// for every *.py file in name order, with carriage returns removed.
	std::vector<std::string> names;
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA((dir + "/*.py").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return "";
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			names.push_back(fd.cFileName);
	} while (FindNextFileA(h, &fd));
	FindClose(h);
	std::sort(names.begin(), names.end());

	unsigned long long hash = 0xcbf29ce484222325ULL;
	auto feed = [&](unsigned char byte) {
		hash ^= byte;
		hash *= 0x100000001b3ULL;
	};
	for (const std::string& name : names)
	{
		for (char c : name)
			feed((unsigned char)c);
		feed(0);
		bool ok = false;
		const std::string content = TextUtil::ReadUtf8File(dir + "/" + name, &ok);
		for (char c : content)
			if (c != '\r')
				feed((unsigned char)c);
		feed(0);
	}
	char buf[32];
	sprintf_s(buf, "%016llx", hash);
	return buf;
}

void AssetCache::Begin()
{
	const bool missing = AnyRequiredMissing();
	const bool haveGenerator = DirExists(GENERATOR_DIR);
	bool stale = false;
	if (haveGenerator && !missing)
	{
		bool ok = false;
		const std::string manifest = TextUtil::ReadUtf8File(std::string(ASSET_DIR) + "manifest.txt", &ok);
		const std::string expected = "source_hash=" + ComputeSourceHash(GENERATOR_DIR);
		stale = TextUtil::Trim(manifest) != expected;
	}

	if (!missing && !stale)
	{
		m_State = State::Ready;
		return;
	}
	m_Reason = missing ? "missing" : "stale";
	if (!haveGenerator)
	{
		m_State = State::Failed;
		m_Error = "Assets are missing and Tools/asset_gen was not found.";
		return;
	}
	if (!StartBuild())
	{
		if (missing)
		{
			m_State = State::Failed;
			m_Error = "Could not start Python to generate assets (python + Pillow + numpy required).";
		}
		else
		{
			// Existing assets still work; they are just older than the generator sources.
			std::cout << "Asset generator could not be started; using the existing assets.\n";
			m_State = State::Ready;
		}
		return;
	}
	m_State = State::Building;
}

bool AssetCache::StartBuild()
{
	SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
	HANDLE readPipe = nullptr, writePipe = nullptr;
	if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
		return false;
	SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

	const char* commands[] = {
		"python -u \"../Tools/asset_gen/build.py\"",
		"py -3 -u \"../Tools/asset_gen/build.py\"",
	};
	for (const char* cmd : commands)
	{
		STARTUPINFOA si = {};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdOutput = writePipe;
		si.hStdError = writePipe;
		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		PROCESS_INFORMATION pi = {};
		std::string line = cmd;
		if (CreateProcessA(nullptr, &line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
		{
			CloseHandle(pi.hThread);
			CloseHandle(writePipe);
			m_Process = pi.hProcess;
			m_Pipe = readPipe;
			std::cout << "Generating assets (" << m_Reason << ")...\n";
			return true;
		}
	}
	CloseHandle(readPipe);
	CloseHandle(writePipe);
	return false;
}

void AssetCache::HandleLine(const std::string& raw)
{
	const std::string line = TextUtil::Trim(raw);
	if (line.compare(0, 9, "PROGRESS ") == 0)
	{
		std::istringstream ss(line.substr(9));
		ss >> m_Done >> m_Total >> m_Item;
	}
	else if (!line.empty())
		std::cout << "[asset_gen] " << line << "\n";
}

void AssetCache::Poll()
{
	if (m_State != State::Building)
		return;
	HANDLE pipe = static_cast<HANDLE>(m_Pipe);
	DWORD avail = 0;
	while (PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0)
	{
		char buf[4096];
		DWORD read = 0;
		if (!ReadFile(pipe, buf, std::min<DWORD>(avail, sizeof(buf)), &read, nullptr) || read == 0)
			break;
		m_Buffer.append(buf, read);
		size_t nl;
		while ((nl = m_Buffer.find('\n')) != std::string::npos)
		{
			HandleLine(m_Buffer.substr(0, nl));
			m_Buffer.erase(0, nl + 1);
		}
	}

	HANDLE proc = static_cast<HANDLE>(m_Process);
	if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0)
	{
		DWORD code = 1;
		GetExitCodeProcess(proc, &code);
		if (!m_Buffer.empty())
			HandleLine(m_Buffer);
		Close();
		if (code == 0)
			m_State = State::Ready;
		else
		{
			m_Error = "Asset generator failed (exit code " + std::to_string(code) + ").";
			m_State = AnyRequiredMissing() ? State::Failed : State::Ready;
			std::cout << m_Error << "\n";
		}
	}
}

void AssetCache::Close()
{
	if (m_Pipe)
		CloseHandle(static_cast<HANDLE>(m_Pipe));
	if (m_Process)
		CloseHandle(static_cast<HANDLE>(m_Process));
	m_Pipe = nullptr;
	m_Process = nullptr;
}
