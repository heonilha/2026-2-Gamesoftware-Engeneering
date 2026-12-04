#include "stdafx.h"
#include "Replay.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <direct.h>
#include <fstream>
#include <iostream>
#include <sstream>

namespace
{
	uint64_t Fnv(uint64_t h, const char* p, size_t n)
	{
		for (size_t i = 0; i < n; ++i)
		{
			h ^= (unsigned char)p[i];
			h *= 1099511628211ull;
		}
		return h;
	}

	std::string Hex(uint64_t v)
	{
		char buf[24];
		sprintf_s(buf, "%016llx", (unsigned long long)v);
		return buf;
	}
}

uint64_t InputTape::DataHash()
{
	static const char* FILES[] = {
		"./Assets/data/world.txt", "./Assets/data/rumors.txt", "./Assets/data/schedule.txt",
		"./Assets/data/quests.txt", "./Assets/data/rpg.txt", "./Assets/data/events.txt", "./Assets/dialogue.txt",
	};
	uint64_t h = 1469598103934665603ull;
	for (const char* path : FILES)
	{
		std::ifstream in(path, std::ios::binary);
		std::stringstream ss;
		ss << in.rdbuf();
		const std::string s = ss.str();
		std::string clean;   // line endings do not matter (git may hand out CRLF or LF)
		clean.reserve(s.size());
		for (char c : s)
			if (c != '\r')
				clean += c;
		h = Fnv(h, clean.data(), clean.size());
		h = Fnv(h, "|", 1);
	}
	return h;
}

bool InputTape::StartRecord(const std::string& path, uint32_t seed, int scene)
{
	if (fopen_s(&m_File, path.c_str(), "wb") != 0 || !m_File)
	{
		std::cout << "record: cannot write " << path << "\n";
		m_File = nullptr;
		return false;
	}
	m_Mode = Mode::Record;
	m_Path = path;
	m_Seed = seed;
	m_Data = DataHash();
	m_Scene = scene;
	Write("haetsal-replay 1");
	Write("seed " + std::to_string(seed));
	Write("data " + Hex(m_Data));
	Write("scene " + std::to_string(scene));
	std::cout << "record: writing input to " << path << "\n";
	return true;
}

bool InputTape::LoadReplay(const std::string& path)
{
	std::ifstream in(path);
	if (!in)
	{
		std::cout << "replay: cannot read " << path << "\n";
		return false;
	}
	std::string line;
	if (!std::getline(in, line) || line.compare(0, 14, "haetsal-replay") != 0)
	{
		std::cout << "replay: " << path << " is not a replay tape\n";
		return false;
	}
	while (std::getline(in, line))
	{
		std::istringstream ls(line);
		std::string key;
		ls >> key;
		if (key == "seed")
			ls >> m_Seed;
		else if (key == "data")
		{
			std::string hex;
			ls >> hex;
			m_Data = strtoull(hex.c_str(), nullptr, 16);
		}
		else if (key == "scene")
			ls >> m_Scene;
		else if (key == "f")
		{
			int tick = 0, inside = 0;
			Input::Frame f;
			std::string keys;
			ls >> tick >> keys >> f.mx >> f.my >> inside;
			f.keys = (uint32_t)strtoul(keys.c_str(), nullptr, 16);
			f.inside = inside != 0;
			m_Frames.push_back({ tick, f });
		}
		else if (key == "h")
		{
			Checkpoint cp;
			std::string total, part;
			ls >> cp.tick >> total;
			cp.total = strtoull(total.c_str(), nullptr, 16);
			while (ls >> part)
			{
				const size_t eq = part.find('=');
				if (eq != std::string::npos)
					cp.parts.push_back({ part.substr(0, eq), strtoull(part.c_str() + eq + 1, nullptr, 16) });
			}
			m_Checks.push_back(cp);
		}
		else if (key == "end")
			ls >> m_End;
	}
	if (m_End < 0)   // the recording was cut off (crash, killed process): play what is there
		m_End = m_Checks.empty() ? (m_Frames.empty() ? 0 : m_Frames.back().first + 1) : m_Checks.back().tick;
	m_Mode = Mode::Replay;
	m_Path = path;
	std::cout << "replay: " << path << "  " << m_End << " ticks (" << m_End / 60 << " s), "
		<< m_Frames.size() << " input changes, " << m_Checks.size() << " checkpoints\n";
	if (m_Data != DataHash())
		std::cout << "replay: WARNING - the data files changed since this was recorded; it will likely diverge\n";
	return true;
}

void InputTape::Write(const std::string& line)
{
	if (!m_File)
		return;
	fputs(line.c_str(), m_File);
	fputc('\n', m_File);
}

void InputTape::Record(int tick, const Input::Frame& f)
{
	if (m_Mode != Mode::Record || (m_HasLast && f == m_Last))
		return;
	char buf[96];
	sprintf_s(buf, "f %d %x %d %d %d", tick, f.keys, f.mx, f.my, f.inside ? 1 : 0);
	Write(buf);
	m_Last = f;
	m_HasLast = true;
}

Input::Frame InputTape::FrameAt(int tick)
{
	while (m_Next < m_Frames.size() && m_Frames[m_Next].first <= tick)
		m_Cur = m_Frames[m_Next++].second;
	return m_Cur;
}

void InputTape::Check(const Checkpoint& cp)
{
	if (m_Mode == Mode::Record)
	{
		std::string line = "h " + std::to_string(cp.tick) + " " + Hex(cp.total);
		for (const auto& p : cp.parts)
			line += " " + p.first + "=" + Hex(p.second);
		Write(line);
		fflush(m_File);   // a crash still leaves a usable tape
		return;
	}
	if (m_Mode != Mode::Replay)
		return;
	if (m_Checks.empty())
	{
		m_Produced.push_back(cp);   // an unsealed (scripted) tape: these become its reference hashes
		return;
	}
	while (m_NextCheck < m_Checks.size() && m_Checks[m_NextCheck].tick < cp.tick)
		++m_NextCheck;
	if (m_NextCheck >= m_Checks.size() || m_Checks[m_NextCheck].tick != cp.tick)
		return;
	const Checkpoint& want = m_Checks[m_NextCheck++];
	if (want.total == cp.total)
	{
		++m_Matched;
		return;
	}
	if (++m_Mismatches > 3)
		return;   // the first few are enough; everything after a divergence differs anyway
	std::ostringstream note;
	note << "MISMATCH at tick " << cp.tick << " (" << cp.tick / 60.f << " s):";
	for (const auto& w : want.parts)
		for (const auto& g : cp.parts)
			if (g.first == w.first && g.second != w.second)
				note << " " << w.first;
	std::cout << "replay: " << note.str() << "\n";
	m_Notes.push_back(note.str());
}

bool InputTape::Seal(int tick)
{
	// header with the world it actually ran in, the input as given, then the hashes this run produced
	std::ofstream out(m_Path, std::ios::binary | std::ios::trunc);
	if (!out)
		return false;
	out << "haetsal-replay 1\n";
	out << "seed " << m_WorldSeed << "\n";
	out << "data " << Hex(DataHash()) << "\n";
	out << "scene " << m_Scene << "\n";
	for (const auto& fr : m_Frames)
	{
		char buf[96];
		sprintf_s(buf, "f %d %x %d %d %d\n", fr.first, fr.second.keys, fr.second.mx, fr.second.my, fr.second.inside ? 1 : 0);
		out << buf;
	}
	for (const Checkpoint& cp : m_Produced)
	{
		out << "h " << cp.tick << " " << Hex(cp.total);
		for (const auto& p : cp.parts)
			out << " " << p.first << "=" << Hex(p.second);
		out << "\n";
	}
	out << "end " << tick << "\n";
	return out.good();
}

void InputTape::Finish(int tick)
{
	if (m_Finished)
		return;
	m_Finished = true;
	if (m_Mode == Mode::Record)
	{
		Write("end " + std::to_string(tick));
		if (m_File)
			fclose(m_File);
		m_File = nullptr;
		std::cout << "record: " << tick << " ticks (" << tick / 60 << " s) saved to " << m_Path << "\n";
	}
	else if (m_Mode == Mode::Replay)
	{
		// first line for scripts / CI: OK|DIVERGED|SEALED matched mismatched ticks, then the mismatch notes
		const char* verdict = m_Mismatches != 0 ? "DIVERGED" : "OK";
		if (m_Checks.empty())
			verdict = Seal(tick) ? "SEALED" : "SEAL-FAILED";
		std::cout << "replay: " << verdict << " - " << (m_Checks.empty() ? (int)m_Produced.size() : m_Matched)
			<< " checkpoints, " << m_Mismatches << " mismatched, " << tick << " ticks\n";
		_mkdir("logs");
		std::ofstream out("logs/replay_result.txt");
		if (out)
		{
			out << verdict << " " << (m_Checks.empty() ? (int)m_Produced.size() : m_Matched) << " " << m_Mismatches << " " << tick << "\n";
			for (const std::string& n : m_Notes)
				out << n << "\n";
		}
	}
}
