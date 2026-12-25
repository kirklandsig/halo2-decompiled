/* Appending to a string in a buffer of 0x100 characters. */

#ifndef STRING_APPEND_H
#define STRING_APPEND_H

/* Appends suffix to a string in a buffer of 0x100 characters and returns the string. What does not fit is
   cut off, and the string always stays terminated. */
char *__fastcall string_append_suffix(char *string, const char *suffix);

#endif
