/* The game's unicode strings, which have 16-bit characters: copying, appending, formatting and conversion
   to and from ASCII and UTF-8. */

#ifndef UNICODE_STRINGS_H
#define UNICODE_STRINGS_H

#include "base_definitions.h"

struct utf32;

/* Appends source to destination. maximum_count is the size of the destination in characters, with the
   terminator; what does not fit is left out. */
word *__fastcall unicode_string_append(word *destination, const word *source, long maximum_count);

/* Changes a string to upper case in place: the ASCII letters and, of the accented ones, only the e and the
   o with an acute accent. It can change maximum_count + 1 characters. */
word *__fastcall unicode_string_upper(word *string, long maximum_count);

/* Formats into the buffer and returns the length, or a negative number if the text does not fit. A text
   that fills the buffer is not terminated. Despite its name the function takes the arguments
   themselves. */
int __cdecl unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);

/* Formats into the buffer, cuts off what does not fit and always terminates the text. */
void __cdecl unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...);

/* Converts to ASCII. */
void __fastcall unicode_string_to_ascii(const word *source, char *destination, long maximum_count);

/* The characters that change the justification of the text after them. The escapes |l, |r and |c stand for them. */
enum
{
	_text_character_left = 0xe405,
	_text_character_right,
	_text_character_center
};

/* Gets what an escape stands for, which is written as '|' and a character: l, r and c align the text that
   follows to the left, right and center (_text_character_left and so on), n ends the line and t is a tab. */
long __fastcall unicode_escape_character_lookup(word character, bool *found);

/* Converts ASCII to unicode. */
void __fastcall ascii_string_to_unicode(const char *source, word *destination, long maximum_count);

/* A break needs a nonzero previous character and either white space before the break or an East Asian
   character on either side. The first must be allowed to end a line and the second to begin one. */
bool __fastcall unicode_line_break_allowed(utf32 previous, utf32 character);

/* Tells whether a character is in the private use area, which the game uses for codes of its own. */
bool __fastcall unicode_character_is_private_use(word character);

/* Checks UTF-8 byte patterns only, so overlong encodings pass. */
void __fastcall utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);

long __fastcall utf8_encode_character(dword value, byte *buffer, long buffer_size);

#endif
