/* Appending to a string in a buffer of a fixed size. */

#ifndef STRING_APPEND_H
#define STRING_APPEND_H

/* the characters that the buffer must have room for */
enum { k_appended_string_capacity = 0x100 };

/* Appends suffix to a string in such a buffer and returns the string. What does not fit is
   cut off, and the string always stays terminated. */
char *__fastcall string_append_suffix(char *string, const char *suffix);

#endif
