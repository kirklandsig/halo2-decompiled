/* Tree overlap queries test separate bytes for timer space, filter approval and the collector's stop request. */

#ifndef HAVOK_QUERY_FLAGS_H
#define HAVOK_QUERY_FLAGS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The query treats any nonzero byte as true. */
struct s_flag_byte
{
	byte value;
	bool is_set() const;

	/* Store the byte unchanged and return this flag. */
	s_flag_byte *set(byte new_value);
};

/* This view of c_havok_collision_body_pair_collector in havok_flip_collectors.h reads its early_out flag.
   copy_value copies the flag to output and returns output. */
struct c_havok_collector_stop_flag
{
	byte collector_vtable[4]; // Space for the virtual table pointer before the stop byte.
	byte value;

	byte *copy_value(byte *output) const;
};

/* An overlap query over a shape list stops when a child sets done. */
struct c_havok_shape_list_stop_collector
{
	virtual ~c_havok_shape_list_stop_collector() {}

	bool done;

	c_havok_shape_list_stop_collector() : done(false) {}
};

CHECK_OFFSET(c_havok_shape_list_stop_collector, done, 4);

#endif
