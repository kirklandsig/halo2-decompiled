// @flags /O2 /arch:SSE /Gr

// Timer, filter and collector queries use the same type for their flags.
// Assignment preserves the whole byte. A test treats every nonzero value as true.
#include "havok_query_flags.h"

// @retail 0x183e20
bool s_flag_byte::is_set() const
{
	return value != 0;
}

// @retail 0x183e30
s_flag_byte *s_flag_byte::set(byte new_value)
{
	value = new_value;
	return this;
}
