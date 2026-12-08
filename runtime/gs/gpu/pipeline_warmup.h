// The compute pipelines BT2 draws with, compiled before the game's first frame (docs/plans/launcher/
// ROBUSTNESS_AND_SPEED_PLAN.md, D6). A pipeline the driver has not compiled before took 20 to 700 ms when a draw first
// needed it, a stall in play; paraLLEl-GS's own start-up compile (thousands of variants, over a minute on a cold driver
// cache) reached the ones BT2 uses too late. The list (pipeline_list.inc: each pipeline's compute shader by its hash,
// its specialization constants and its static state, numbers only) is compiled on most of the processor's threads while
// the renderer starts, before paraLLEl-GS's start-up compile; a shader the list names that the build does not have (a
// changed shader) is skipped. BT2_PIPELINE_RECORD=<file> records the pipelines a run's draws compile instead, with no
// compile ahead, into that file in the list's form, kept with what it held (a union); copy it over pipeline_list.inc.
#pragma once
#include <string>

namespace Vulkan {class Device;}

namespace pipeline_warmup {
// Before paraLLEl-GS starts on `device`: counts the pipelines compiled while drawing, records them when asked, and
// with BT2_PIPELINE_RECORD turns paraLLEl-GS's start-up compile off (so every pipeline a draw needs is compiled then).
void install(Vulkan::Device& device);
// The list compiled; returns when done. Nothing when recording.
void compileKnown(Vulkan::Device& device);
// "Pipelines: ..." for the end of a run; empty when nothing was installed.
std::string summary();
}
