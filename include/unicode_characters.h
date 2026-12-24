/* The type of a single unicode character, and the copying of the game's strings, which have 16-bit
   characters (unicode_strings.cpp). */

#ifndef UNICODE_CHARACTERS_H
#define UNICODE_CHARACTERS_H

/* a whole character in 32 bits */
struct utf32
{
	long value;
};

/* maximum_count is the size of the destination in characters, with the terminator */
void unicode_string_copy(word *destination, const word *source, long maximum_count);

#endif
