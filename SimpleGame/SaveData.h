#pragma once

#include "Rpg.h"

// Player progression persisted to save/save.txt (UTF-8, one "key values..." pair per line).
// Writes go to a temp file that then replaces the old save, so a crash mid-write never
// leaves a half-written save behind. Unknown keys are ignored, missing keys keep defaults.
namespace SaveData
{
	bool Exists();
	bool Save(const PlayerProgress& p);
	bool Load(PlayerProgress& p);   // leaves p untouched on failure
}
