/* Append a suffix to a fixed-size string such as a saved game path or a font name. */

#ifndef STRING_APPEND_H
#define STRING_APPEND_H

/* Buffer size in bytes, including the terminating zero. */
enum { k_appended_string_capacity = 0x100 };

/* Append as much of suffix as fits and return string. The buffer must hold at least
   k_appended_string_capacity bytes. Fill unused bytes up to that limit with zeros.
   Always zero the last byte at that limit, even if the original string has no terminator. */
char *__fastcall string_append_suffix(char *string, const char *suffix);

#endif
