// @flags /O2 /arch:SSE /Gr

// Tree overlap queries use one-byte flags for room in the timing buffer, filter approval
// and the collector's stop request.
// Assignment preserves the whole byte. A test treats every nonzero value as true.
#include "physlib_query_flags.h"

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
