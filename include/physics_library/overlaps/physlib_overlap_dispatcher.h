/* The dispatcher tells listeners when two objects' bounding boxes start or stop overlapping.
   The broad phase finds these pairs before the collision agents test the shapes for contact.
   The dispatcher filters new pairs before reporting them. */

#ifndef PHYSLIB_OVERLAP_DISPATCHER_H
#define PHYSLIB_OVERLAP_DISPATCHER_H

#include "physlib_referenced_objects.h"
#include "physlib_stack_arrays.h"
#include "layout_checks.h"

/* The answer of a collision filter, defined in physlib_matrix_compare.h. */
struct s_physlib_bool_result;

/* Returns true if the dispatcher may report the new overlap to its listener.
   Both arguments are collidables, the records that link shapes to their owners.
   The dispatcher calls accept through c_physlib_broadphase_pair_filter in physlib_broadphase_pairs.h,
   which declares the same entry. */
class c_physlib_pair_filter_interface
{
public:
	virtual s_physlib_bool_result accept(void const *first, void const *second) = 0;
};

/* The dispatcher receives a pointer to the second base of this reference-counted filter. */
class c_physlib_referenced_pair_filter : public c_physlib_referenced_object, public c_physlib_pair_filter_interface
{
};

/* A listener that the dispatcher calls when two objects start or stop overlapping, seen only by its virtual table.
   The calls are those of c_physlib_broadphase_pair_listener in pair_island_recorder.h. */
struct s_physlib_pair_callback_interface
{
	void const *vtable;
};

/* The dispatcher selects a listener by the kinds of the two objects.
   This is a view of c_physlib_pair_dispatch_table in physlib_pair_dispatch.h, a table of 8 by 8 listener pointers, one
   for each pair of kinds. body_pair_listener is its entry [1][1], for two rigid bodies.
   An island puts itself in that entry while it updates its pairs.
   Inserting or removing a fixed body temporarily replaces that entry to collect its pairs.
   The other entries keep their listeners. */
class c_physlib_overlap_dispatcher
{
public:
	char listener_slots_before_body_pair[0x24];
	s_physlib_pair_callback_interface *body_pair_listener;
	char listener_slots_after_body_pair[0x100 - 0x28];
	/* The default listener of the table, which ignores both events.
	   Callers put it back in body_pair_listener after using a temporary one. */
	s_physlib_pair_callback_interface default_listener;

	void set_body_pair_listener(s_physlib_pair_callback_interface *value) { body_pair_listener = value; }

	/* Tells the listener for the two object kinds of each pair that the overlap starts or ends.
	   When both lists have entries, the caller must first put each in the order given by
	   physlib_broadphase_prepare_pair_list, or matching additions and removals would not cancel.
	   Only additions go through the filter. */
	void physlib_broadphase_dispatch_pair_changes(
		s_physlib_overlap_pair const *added, long added_count,
		s_physlib_overlap_pair const *removed, long removed_count,
		c_physlib_pair_filter_interface *pair_filter);
};

CHECK_OFFSET(c_physlib_overlap_dispatcher, body_pair_listener, 0x24);
CHECK_OFFSET(c_physlib_overlap_dispatcher, default_listener, 0x100);

#endif
