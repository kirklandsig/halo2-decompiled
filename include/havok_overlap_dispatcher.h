/* The broad phase reports which pairs of objects start or stop overlapping. The dispatcher filters the new
   pairs and tells a listener about each change. */

#ifndef HAVOK_OVERLAP_DISPATCHER_H
#define HAVOK_OVERLAP_DISPATCHER_H

#include "havok_referenced_objects.h"
#include "havok_stack_arrays.h"
#include "layout_checks.h"

/* The dispatcher calls the filter through this base. The full accept signature is in havok_broadphase_pairs.h. */
class c_havok_pair_filter_interface
{
public:
	virtual void slot_0() {}
};

/* The dispatcher receives a pointer to the second base of this reference-counted listener. */
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

/* The dispatcher forwards pairs to the current callback. */
struct s_havok_pair_callback_interface
{
	void const *table;
};

/* The world's pair listener table. Entity insertion may temporarily replace one listener
   to collect pairs for a fixed body. */
class c_havok_overlap_dispatcher
{
public:
	char unknown0[0x24];
	s_havok_pair_callback_interface *handler;
	char unknown28[0x100 - 0x28];
	/* Callers restore this handler after using a temporary one. */
	s_havok_pair_callback_interface own_handler;

	void set_handler(s_havok_pair_callback_interface *value) { handler = value; }

	/* When both lists have entries, havok_broadphase_prepare_pair_list prepares each
	   so that matching additions and removals cancel. Only additions go through the filter. */
	void havok_broadphase_dispatch_pair_changes(
		s_havok_stack_pair_entry const *added, long added_count,
		s_havok_stack_pair_entry const *removed, long removed_count,
		c_havok_pair_filter_interface *pair_filter);
};

CHECK_OFFSET(c_havok_overlap_dispatcher, handler, 0x24);
CHECK_OFFSET(c_havok_overlap_dispatcher, own_handler, 0x100);

#endif
