// @flags /O2 /GL-
// The four report levels and the fallback all discard their output.
// The callbacks must stay in a separate file so the calls from the report handler remain.

#include "physlib_report_output_stubs.h"

void __cdecl physlib_ignore_level_zero_report(char const *) {}
void __cdecl physlib_ignore_level_one_report(char const *) {}
void __cdecl physlib_ignore_level_two_report(char const *) {}
void __cdecl physlib_ignore_level_three_report(char const *) {}
void __cdecl physlib_ignore_unknown_report_level() {}
