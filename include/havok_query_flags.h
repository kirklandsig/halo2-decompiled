#ifndef HAVOK_QUERY_FLAGS_H
#define HAVOK_QUERY_FLAGS_H

#include "base_definitions.h"

// The timing, filter and collector tests share the game's one-byte flag helpers.
struct s_flag_byte
{
	byte value;
	bool is_set() const;
	s_flag_byte *set(byte new_value);
};

#endif
