/* Append a suffix to a fixed-size string such as a saved game path or a font name. */

#ifndef STRING_APPEND_H
#define STRING_APPEND_H

/* Buffer size in bytes, including the terminating zero. */
enum { k_appended_string_capacity = 0x100 };

/* Appends suffix to a string in such a buffer and returns the string. What does not fit is
   cut off, and the string always stays terminated. */
char *__fastcall string_append_suffix(char *string, const char *suffix);

#endif
