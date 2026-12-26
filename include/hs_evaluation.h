/* Scripts can wake a sleeping thread and show the result of a verbose expression as text. */

#ifndef HS_EVALUATION_H
#define HS_EVALUATION_H

/* Each formatter needs a positive buffer size in bytes including the terminator. Only the enum
   formatter needs the type to select a table of names. Booleans print as true or false. */
void __stdcall hs_boolean_format(long type, bool value, char *buffer, long maximum_count);

/* The formatter receives the bits of a real in the integer slot used by t_hs_value_formatter. Both types
   share a stack slot on x86, but other platforms may pass them in different registers. */
void __stdcall hs_real_format(long type, long value, char *buffer, long maximum_count);

void __stdcall hs_short_integer_format(long type, short value, char *buffer, long maximum_count);
void __stdcall hs_long_integer_format(long type, long value, char *buffer, long maximum_count);
void __stdcall hs_string_format(long type, const char *value, char *buffer, long maximum_count);

/* Supply a type from game difficulty through network event and a valid zero-based value. */
void __stdcall hs_enum_format(short type, short value, char *buffer, long maximum_count);

/* Restore an overridden wait. Otherwise clear the sleep timer and cancel a condition wait in
   either of the top two frames, including its pending test. Finished threads ignore wake requests. */
void __stdcall hs_thread_wake(long thread_index);

#endif
