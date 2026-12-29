#include "port_differences.h"

// The gain that a sound has by default. It is defined here, apart from its users, because the original loads it
// from memory (0x444ae0) each time: with the definition in sight, link-time optimization would put a plain zero
// into ai_play_sound_and_wait, ai_dialogue_play_object_line, hs_sound_play_impulse and
// hs_sound_play_labeled_impulse.
// The PC version has it in src/globals.cpp.
CONSOLE_ONLY(extern long const g_sound_source_default_gain = 0;)

// A counter of the sound library on the disc. The version of the library that this build links with has none.
// The PC version's own sound library has one.
CONSOLE_ONLY(extern "C" unsigned long g_sound_processor_restart_count = 0;)
