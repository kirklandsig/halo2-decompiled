/* Tree overlap queries test a byte for timer space, filter approval and the collector's stop request. */

#ifndef HAVOK_QUERY_FLAGS_H
#define HAVOK_QUERY_FLAGS_H

#include "base_definitions.h"

/* The query treats any nonzero byte as true. */
struct s_flag_byte
{
	byte value;
	bool is_set() const;

	/* Store the byte unchanged and return this flag. */
	s_flag_byte *set(byte new_value);
};

/* The collector returns a pointer to a copy of its stop flag. */
struct c_havok_collector_stop_flag
{
	byte unknown00[4];
	byte value;

	byte *copy_value(byte *output) const;
};

#endif
