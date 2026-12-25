// @flags /O2 /GL-
// The four report levels and the fallback all discard their output. Keeping the callbacks in this
// file preserves the separate calls, which share the empty body of callback_empty in the game.

#include "havok_report_output_stubs.h"

void __cdecl havok_ignore_level_zero_report(char const *) {}
void __cdecl havok_ignore_level_one_report(char const *) {}
void __cdecl havok_ignore_level_two_report(char const *) {}
void __cdecl havok_ignore_level_three_report(char const *) {}
void __cdecl havok_ignore_unknown_report_level() {}
