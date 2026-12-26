/* Havok's error handler passes the formatted report to levels 0 through 3 and no text to the
   fallback. The game discards all five kinds of report. */

#ifndef HAVOK_REPORT_OUTPUT_STUBS_H
#define HAVOK_REPORT_OUTPUT_STUBS_H

void __cdecl havok_ignore_level_zero_report(char const *);
void __cdecl havok_ignore_level_one_report(char const *);
void __cdecl havok_ignore_level_two_report(char const *);
void __cdecl havok_ignore_level_three_report(char const *);
void __cdecl havok_ignore_unknown_report_level();

#endif
