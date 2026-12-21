// A fault of the English disc, put right: Super Saiyan 2 Goku's win lines (docs/plans/sound/SOUND_OUTPUT_PLAN.md, "A win
// line for the wrong opponent"). A fighter's voice is 100 files; the game plays file base + 100 * fighter + line, and
// a win line is 30 plus a number the fighter's own data gives for the opponent. On the English disc the eight win lines
// of fighter 2 lie two files early (28 to 35 instead of 30 to 37), so against Gohan it said "Sorry, Grandpa", the
// line for Grandpa Gohan. The Japanese files, and every other fighter's, are in their places.
#pragma once
#include <cstdint>

class EeRuntime;

namespace voice_lines {
// The file number within the fighter's 100 that holds `line`.
std::uint32_t file(std::uint32_t fighter,std::uint32_t line,bool english);
// Wraps the function that plays a fighter's line (0x101608) when its code is the expected one; whether it did.
bool install(EeRuntime& runtime);
}
