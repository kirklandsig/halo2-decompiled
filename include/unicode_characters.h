/* The type of a single unicode character, and the copying of the game's strings, which have 16-bit
   characters (unicode_strings.cpp). */

#ifndef UNICODE_CHARACTERS_H
#define UNICODE_CHARACTERS_H

/* a whole character in 32 bits */
struct utf32
{
	long value;
};

enum
{
	/* shown in place of a character that a text may not have */
	k_hollow_square = 0x25a1,

	/* the private use area, where the game's fonts have their icons (user_interface_text_parser.h) */
	k_first_private_use_character = 0xe000,
	k_last_private_use_character = 0xf8ff
};

/* maximum_count is the size of the destination in characters, with the terminator */
void unicode_string_copy(word *destination, const word *source, long maximum_count);

#endif
