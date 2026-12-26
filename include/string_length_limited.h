/* The length of a string in a buffer of known size, which may lack the ending zero. */

#ifndef STRING_LENGTH_LIMITED_H
#define STRING_LENGTH_LIMITED_H

/* Return the byte count before the first zero, or size if the buffer contains no zero. */
unsigned long __fastcall string_length_limited(char const *string, unsigned long size);

#endif
