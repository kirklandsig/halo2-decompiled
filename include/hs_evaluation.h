/* Scripts can wake a sleeping thread. Verbose evaluation formats supported results in a local
   buffer and discards the text. */

#ifndef HS_EVALUATION_H
#define HS_EVALUATION_H

/* Each formatter needs a positive buffer size in bytes including the terminator. Only the enum
   formatter needs the type to select a table of names. Booleans print as true or false. */
void __stdcall hs_boolean_format(long type, bool value, char *buffer, long maximum_count);

/* Writes a real number as decimal text in the supplied buffer.
   The formatter receives the bits of a real in the integer slot used by t_hs_value_formatter.
   Both types share a stack slot on x86, but other platforms may pass them in different registers. */
void __stdcall hs_real_format(long type, long value, char *buffer, long maximum_count);

void __stdcall hs_short_integer_format(long type, short value, char *buffer, long maximum_count);
void __stdcall hs_long_integer_format(long type, long value, char *buffer, long maximum_count);
void __stdcall hs_string_format(long type, const char *value, char *buffer, long maximum_count);

/* Supply a type from game difficulty through network event and a zero-based value with a name.
   HUD corners have names only at indices 0 through 4. The formatter does no bounds checking. */
void __stdcall hs_enum_format(short type, short value, char *buffer, long maximum_count);

/* Finished threads ignore wake requests. Restore an overridden wait if present. Otherwise clear
   the sleep timer and pop through the first condition wait in the top two frames, including any
   pending argument evaluation. The index test also matches a call to scenario script 21. */
void __stdcall hs_thread_wake(long thread_index);

#endif
