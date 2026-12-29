// @flags /O2 /GL-
// The physics library copies a type name into the caller's buffer and reports its full length even if the copy is
// shorter.
#include "physlib_type_descriptor.h"
#include "physlib_string_operations.h"

// Copies the type name into the buffer and returns its full length in bytes, even if the copy is shorter.
// The descriptor must have a name even when size is zero and the caller only needs the length.
// The copy includes a terminator only if size exceeds the name length.
// @retail 0x2d95a0
unsigned int c_physlib_type_descriptor::physlib_type_descriptor_copy_name(char *buffer, unsigned int size) const
{
	physlib_string_copy_bounded(buffer, text, size);
	return physlib_string_get_length(text);
}
