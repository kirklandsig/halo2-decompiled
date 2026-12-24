/* UNICODE_CHARACTERS.H: unicode character and conversion types */

#ifndef UNICODE_CHARACTERS_H
#define UNICODE_CHARACTERS_H

struct utf32
{
	long value;
};

void unicode_string_copy(word *destination, const word *source, long maximum_count);

#endif
