/* Tree overlap queries test separate bytes for timer space, filter approval and the collector's stop request. */

#ifndef PHYSLIB_QUERY_FLAGS_H
#define PHYSLIB_QUERY_FLAGS_H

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

/* This view of c_physlib_collision_body_pair_collector in physlib_flip_collectors.h reads its early_out flag.
   copy_value copies the flag to output and returns output. */
struct c_physlib_collector_stop_flag
{
	byte collector_vtable[4]; // Space for the virtual table pointer before the stop byte.
	byte value;

	byte *copy_value(byte *output) const;
};

/* An overlap query over a shape list stops when a child sets done. */
struct c_physlib_shape_list_stop_collector
{
	virtual ~c_physlib_shape_list_stop_collector() {}

	bool done;

	c_physlib_shape_list_stop_collector() : done(false) {}
};

CHECK_OFFSET(c_physlib_shape_list_stop_collector, done, 4);

#endif
