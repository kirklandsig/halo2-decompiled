// @flags /O2 /GL-
// Havok (third-party physics library): copies an object's text into a buffer
// of a given size, and gives the text's length.
#include "eight_values_2d96c0.h"
#include "string_helpers_2d8c90.h"

// @retail 0x2d95a0
unsigned int eight_values_2d96c0::function_2d95a0(char *buffer, unsigned int size) const
{
	function_2d8d60(buffer, text, size);
	return string_length_2d8d80(text);
}
