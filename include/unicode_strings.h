/* The game's strings use 16-bit words. Buffer capacities count destination elements, including
   space for a terminator unless the formatting call allows an exact fit. */

#ifndef UNICODE_STRINGS_H
#define UNICODE_STRINGS_H

#include "base_definitions.h"

/* The characters that change the justification of the text after them. The escapes |l, |r and |c stand for them. */
enum
{
	_text_character_left = 0xe405,
	_text_character_right,
	_text_character_center
};

struct utf32;

/* maximum_count includes the text already in destination and its terminator.
   destination must already be terminated. Append as much as fits, terminate and return destination. */
word *__fastcall unicode_string_append(word *destination, const word *source, long maximum_count);

/* Uppercase ASCII letters and acute e and o in place through index maximum_count inclusive. Return string. */
word *__fastcall unicode_string_upper(word *string, long maximum_count);

/* Formats into the buffer and returns the length, or a negative number if the text does not fit. A text
   that fills the buffer is not terminated. Despite its name the function takes the arguments
   themselves. */
int __cdecl unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);

/* maximum_count must be positive. Format up to maximum_count - 1 words and always terminate the text. */
void __cdecl unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...);

/* Replace non-ASCII characters with '?'. Write nothing for a nonpositive capacity. */
void __fastcall unicode_string_to_ascii(const word *source, char *destination, long maximum_count);

/* Decode the character after '|'. Besides alignment, || gives a bar, |n a carriage return and |t a tab.
   An unknown escape returns the bar and clears found so the caller can reuse the character. */
long __fastcall unicode_escape_character_lookup(word character, bool *found);

/* Replace non-ASCII bytes with hollow squares. Write nothing for a nonpositive capacity. */
void __fastcall ascii_string_to_unicode(const char *source, word *destination, long maximum_count);

/* A break needs a nonzero previous character and either white space before the break or an East Asian
   character on either side. The first must be allowed to end a line and the second to begin one. */
bool __fastcall unicode_line_break_allowed(utf32 previous, utf32 character);

/* Tells whether a character is in the private use area, which the game uses for codes of its own. */
bool __fastcall unicode_character_is_private_use(word character);

/* Skip invalid lead bytes and retry after a bad sequence one byte at a time. Overlong sequences pass.
   Only the low word of each character is stored. A full buffer loses its last word to the terminator. */
void __fastcall utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);

/* Return the full byte count even if only a prefix fits, or zero for values above 0x1fffff.
   No terminator is written. */
long __fastcall utf8_encode_character(dword code_point, byte *buffer, long buffer_size);

#endif
