/* Append a suffix to a fixed-size string such as a saved game path or a font name. */

#ifndef STRING_APPEND_H
#define STRING_APPEND_H

/* Buffer size in bytes, including the terminating zero. */
enum { k_appended_string_capacity = 0x100 };

/* Append as much of suffix as fits and return string. Always write zero in the last byte
   of the buffer, even if the original string filled it without a terminator. */
char *__fastcall string_append_suffix(char *string, const char *suffix);

#endif
