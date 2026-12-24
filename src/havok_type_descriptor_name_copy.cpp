// @flags /O2 /GL-
// Havok (third-party physics library): copies an object's text into a buffer
// of a given size, and gives the text's length.
#include "havok_type_descriptor.h"
#include "havok_string_operations.h"

// Copies the name of the type into a buffer and returns the length of the name.
// @retail 0x2d95a0
unsigned int c_havok_type_descriptor::havok_type_descriptor_copy_name(char *buffer, unsigned int size) const
{
	havok_string_copy_bounded(buffer, text, size);
	return havok_string_get_length(text);
}
