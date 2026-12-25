/* The script interpreter looks up built-in functions here and converts their results for callers. */

#ifndef HS_EVALUATION_H
#define HS_EVALUATION_H

void __stdcall hs_boolean_format(long type, bool value, char *buffer, long maximum_count);

/* The formatter receives the bits of a real in the integer slot used by t_hs_value_formatter. Both types
   share a stack slot on x86, but other platforms may pass them in different registers. */
void __stdcall hs_real_format(long type, long value, char *buffer, long maximum_count);

void __stdcall hs_short_integer_format(long type, short value, char *buffer, long maximum_count);
void __stdcall hs_long_integer_format(long type, long value, char *buffer, long maximum_count);
void __stdcall hs_string_format(long type, const char *value, char *buffer, long maximum_count);
void __stdcall hs_enum_format(short type, short value, char *buffer, long maximum_count);

/* Finished threads ignore wake requests. */
void __stdcall hs_thread_wake(long thread_index);

#endif
