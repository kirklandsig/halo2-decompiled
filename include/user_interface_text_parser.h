/* Expands special characters in screen text. */

#ifndef USER_INTERFACE_TEXT_PARSER_H
#define USER_INTERFACE_TEXT_PARSER_H

#include "base_definitions.h"

/* Turns the private use characters among the first count characters of a string into boxes. */
void __fastcall parse_replace_missing_characters(word *string, long count);

/* Expands special characters and converts emoticons to glyphs in place. */
void __fastcall parse_text_substitutions(word *string, long maximum_length);

/* Expands the first 255 characters in place. The destination needs room for 256 including the zero. */
void __fastcall parse_text(word *string);

#endif
