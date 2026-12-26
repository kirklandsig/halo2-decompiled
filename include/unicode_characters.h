/* Characters used by the game's fonts and line breaks, and copying text into a fixed buffer. */

#ifndef UNICODE_CHARACTERS_H
#define UNICODE_CHARACTERS_H

#include "base_definitions.h"

enum
{
	/* replaces non-ASCII bytes in ASCII conversion and private use characters in text entry */
	k_hollow_square = 0x25a1,

	/* the private use area, where the game's fonts have their icons (user_interface_text_parser.h) */
	k_first_private_use_character = 0xe000,
	k_last_private_use_character = 0xf8ff
};

/* The line break tests take one decoded character on each side of a possible break. */
struct utf32
{
	long value;
};

/* maximum_count must be positive and give the destination capacity in words.
   Copy up to maximum_count - 1 words and fill the remaining space with zeros. */
void unicode_string_copy(word *destination, const word *source, long maximum_count);

#endif
