#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Input.h"

// Deterministic record/replay of the fixed-tick simulation.
//
// The game advances in fixed 1/60 s ticks and every random number comes from seeded generators,
// so the whole world is a pure function of (world data, seed, the player's input per tick).
// --record <file> writes that input to a tape together with a hash of the world state every
// CHECK_EVERY ticks; --replay <file> feeds the tape back instead of the keyboard and compares
// the hashes. The first mismatch names the tick and the part of the state that drifted
// (actors / villagers / monsters / rumors / progress), which is how nondeterminism is caught.
//
// Tape format (text, one record per line):
//   haetsal-replay 1
//   seed <layout seed>          the generated world it was recorded in
//   data <hash>                 hash of the data files (world, rumors, schedule, quests, rpg, dialogue)
//   scene <n>                   debug scene it starts from (0 = new game at the hub)
//   f <tick> <keys> <mx> <my> <inside>     input, written only when it changes
//   h <tick> <total> <part>=<hash> ...     state hash checkpoint (after <tick> updates)
//   end <tick>
class InputTape
{
public:
	enum class Mode { Off, Record, Replay };
	static const int CHECK_EVERY = 300;   // 5 seconds of game time

	struct Checkpoint
	{
		int tick = 0;
		uint64_t total = 0;
		std::vector<std::pair<std::string, uint64_t>> parts;
	};

	static uint64_t DataHash();   // FNV-1a over the data files the simulation reads

	bool StartRecord(const std::string& path, uint32_t seed, int scene);
	bool LoadReplay(const std::string& path);

	Mode GetMode() const { return m_Mode; }
	bool Active() const { return m_Mode != Mode::Off; }
	int StartScene() const { return m_Scene; }
	uint32_t Seed() const { return m_Seed; }
	uint64_t Data() const { return m_Data; }
	int EndTick() const { return m_End; }
	bool Finished() const { return m_Finished; }
	bool Passed() const { return m_Mismatches == 0; }

	// record: called once per tick with the input that tick used
	void Record(int tick, const Input::Frame& f);
	// replay: the input for this tick
	Input::Frame FrameAt(int tick);
	// both: after <tick> updates; record writes it, replay compares it
	void Check(const Checkpoint& cp);
	// record: close the tape; replay: print the verdict. A tape without checkpoints (made by
	// Tools/make_tape.py) is "sealed" by its first replay: the hashes it produced are written into it,
	// and every later replay is compared against them.
	void Finish(int tick);
	void SetWorldSeed(uint32_t seed) { m_WorldSeed = seed; }

private:
	void Write(const std::string& line);
	bool Seal(int tick);

	Mode m_Mode = Mode::Off;
	std::string m_Path;
	FILE* m_File = nullptr;
	uint32_t m_Seed = 0;
	uint64_t m_Data = 0;
	int m_Scene = 0;
	int m_End = -1;
	bool m_Finished = false;

	// record
	Input::Frame m_Last;
	bool m_HasLast = false;

	// replay
	std::vector<std::pair<int, Input::Frame>> m_Frames;
	size_t m_Next = 0;
	Input::Frame m_Cur;
	std::vector<Checkpoint> m_Checks;
	size_t m_NextCheck = 0;
	int m_Matched = 0;
	int m_Mismatches = 0;
	std::vector<Checkpoint> m_Produced;   // replay of an unsealed tape
	std::vector<std::string> m_Notes;     // mismatch descriptions for logs/replay_result.txt
	uint32_t m_WorldSeed = 0;
};
