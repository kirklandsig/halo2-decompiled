/* Appends, capitalizes and formats the game's strings of 16-bit characters and converts them to and from ASCII.
   Decodes UTF-8 strings and encodes individual characters as UTF-8. See utf8_string.h to encode a whole string.
   unicode_characters.h declares unicode_string_copy and defines utf32, which the line break test takes.
   Text layout uses the escape codes and the line break test here.
   Buffer capacities count destination elements. String operations reserve space for a terminator
   except that unicode_string_format_get_length can fill the buffer without one.
   utf8_encode_character uses the whole buffer for encoded bytes and writes no terminator. */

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

/* Appends as much of source as fits, terminates the result and returns destination. destination must already be
   terminated. maximum_count includes the text already there and the terminator. */
word *__fastcall unicode_string_append(word *destination, const word *source, long maximum_count);

/* Changes a string to upper case in place through last_index, which is included, and returns it. Only ASCII
   letters and e and o with an acute accent change. If the string goes on after last_index, the next character is
   still read. */
word *__fastcall unicode_string_upper(word *string, long last_index);

/* Formats into the buffer and returns the length, or a negative number if the text does not fit. A text
   that fills the buffer is not terminated. */
int __cdecl unicode_string_format_get_length(word *buffer, long maximum_count, const word *format, ...);

/* Formats up to maximum_count - 1 characters into the buffer and always terminates the text. maximum_count must be
   positive. */
void __cdecl unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...);

/* Converts a string to ASCII, replacing characters outside ASCII with '?'. Writes nothing for a nonpositive
   capacity. */
void __fastcall unicode_string_to_ascii(const word *source, char *destination, long maximum_count);

/* Returns the character or alignment code that an escape stands for, given the character after its '|'. Besides
   alignment, || gives a bar, |n a carriage return and |t a tab. An unknown escape returns the bar and clears
   found so the caller can reuse the character. */
long __fastcall unicode_escape_character_lookup(word character, bool *found);

/* Converts an ASCII string to 16-bit characters, replacing bytes outside ASCII with hollow squares. Writes nothing
   for a nonpositive capacity. */
void __fastcall ascii_string_to_unicode(const char *source, word *destination, long maximum_count);

/* Tells whether a line may break between two characters. The previous one must be white space or either of them
   East Asian. The previous one must also be allowed to end a line and the other to begin one. Nothing may break
   after a zero character. */
bool __fastcall unicode_line_break_allowed(utf32 previous, utf32 character);

/* Tells whether a character is in the private use area, which the game uses for codes of its own. */
bool __fastcall unicode_character_is_private_use(word character);

/* Decodes UTF-8 into 16-bit characters, storing only the low 16 bits of each. Skips invalid lead bytes and retries
   after a bad sequence one byte at a time. Overlong sequences, longer than their character needs, pass. A full
   buffer loses its last character to the terminator. */
void __fastcall utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);

/* Writes a character as UTF-8 and returns its length in bytes, or 0 if it is above 0x1fffff. Bytes that do not fit
   in the buffer are left out, but the length counts them. No terminator is written. */
long __fastcall utf8_encode_character(dword code_point, byte *buffer, long buffer_size);

#endif
