/* The dispatcher tells listeners when two objects' bounding boxes start or stop overlapping.
   The broad phase finds these pairs before the collision agents test the shapes for contact.
   The dispatcher filters new pairs before reporting them. */

#ifndef HAVOK_OVERLAP_DISPATCHER_H
#define HAVOK_OVERLAP_DISPATCHER_H

#include "havok_referenced_objects.h"
#include "havok_stack_arrays.h"
#include "layout_checks.h"

/* The answer of a collision filter, defined in havok_matrix_compare.h. */
struct s_havok_bool_result;

/* Returns true if the dispatcher may report the new overlap to its listener.
   Both arguments are collidables, the records that link shapes to their owners.
   The dispatcher calls accept through c_havok_broadphase_pair_filter in havok_broadphase_pairs.h,
   which declares the same entry. */
class c_havok_pair_filter_interface
{
public:
	virtual s_havok_bool_result accept(void const *first, void const *second) = 0;
};

/* The dispatcher receives a pointer to the second base of this reference-counted filter. */
class c_havok_referenced_pair_filter : public c_havok_referenced_object, public c_havok_pair_filter_interface
{
};

/* The dispatcher calls this listener when two bodies start or stop overlapping. */
struct s_havok_pair_callback_interface
{
	void const *table;
};

/* The dispatcher selects a listener by the kinds of the two objects.
   handler is the entry for two bodies in the table shown in havok_pair_dispatch.h.
   Inserting or removing a fixed body temporarily replaces that entry to collect its pairs.
   The other entries keep their listeners. */
class c_havok_overlap_dispatcher
{
public:
	char listener_slots_before_handler[0x24];
	s_havok_pair_callback_interface *handler;
	char listener_slots_after_handler[0x100 - 0x28];
	/* Callers restore this handler after using a temporary one. */
	s_havok_pair_callback_interface own_handler;

	void set_handler(s_havok_pair_callback_interface *value) { handler = value; }

	/* Tells the listener for the two object kinds of each pair that the overlap starts or ends.
	   When both lists have entries, the caller must first put each in the order given by
	   havok_broadphase_prepare_pair_list, or matching additions and removals would not cancel.
	   Only additions go through the filter. */
	void havok_broadphase_dispatch_pair_changes(
		s_havok_overlap_pair const *added, long added_count,
		s_havok_overlap_pair const *removed, long removed_count,
		c_havok_pair_filter_interface *pair_filter);
};

CHECK_OFFSET(c_havok_overlap_dispatcher, handler, 0x24);
CHECK_OFFSET(c_havok_overlap_dispatcher, own_handler, 0x100);

#endif
