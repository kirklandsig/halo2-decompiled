/* The physics library's error handler passes the formatted report to levels 0 through 3 and no text
   to the fallback. The game discards all five kinds of report. */

#ifndef PHYSLIB_REPORT_OUTPUT_STUBS_H
#define PHYSLIB_REPORT_OUTPUT_STUBS_H

void __cdecl physlib_ignore_level_zero_report(char const *);
void __cdecl physlib_ignore_level_one_report(char const *);
void __cdecl physlib_ignore_level_two_report(char const *);
void __cdecl physlib_ignore_level_three_report(char const *);
void __cdecl physlib_ignore_unknown_report_level();

#endif
