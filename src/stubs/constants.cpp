// Two values that the check against the original needs in a file of their own. The PC version has both elsewhere.
#include "port_differences.h"

// The gain that a sound has by default, in decibels. It is defined here, apart from its users, because the original
// loads it from memory (0x444ae0) each time: with the definition in sight, link-time optimization would put a plain
// zero into ai_play_sound_and_wait, ai_dialogue_play_object_line, hs_sound_play_impulse and
// hs_sound_play_labeled_impulse. The PC version has it in src/main/globals.cpp.
CONSOLE_ONLY(extern long const g_sound_source_default_gain = 0;)

// Counts how often the sound library on the disc had to restart the console's sound processors. The version of the
// library that this build links with has no such counter. The PC version has it in its own sound library and never
// links this file, but the whole-game build for the console does.
extern "C" unsigned long g_sound_processor_restart_count = 0;
