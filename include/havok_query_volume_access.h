/* The game allocates query volumes itself, then hands them to the physics world and reads the bodies
   that overlap them. A placed shape can also report penetrating pairs to a callback. */

#ifndef HAVOK_QUERY_VOLUME_ACCESS_H
#define HAVOK_QUERY_VOLUME_ACCESS_H

#include "base_definitions.h"
#include "havok_components.h"
#include "havok_matrix_compare.h"
#include "havok_contact_presence.h"
#include "havok_reference.h"
#include "havok_world_object_dispatch.h"
#include "layout_checks.h"
#include "observed_query_volume.h"
#include "physics_allocator.h"

/* Allocates the memory for a query volume and returns it. The block records its size in bytes
   so the volume can return it to the allocator. */
PRIVATE __forceinline void *contact_query_allocate(long size)
{
	// The global exposes block release. The allocator view also exposes allocation.
	void *block = ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
		size, k_havok_volume_allocation_tag);
	((c_havok_reference_counted *)block)->allocation_size = (word)size;
	return block;
}

struct c_contact_query_bounds_info;
struct s_contact_body_view;

/* This view of c_contact_query_bounds_volume in havok_bounds_volume.h has no virtual methods and does not
   free the overlap list, to match the original's code. */
#define c_contact_query_bounds_volume_view c_contact_query_bounds_volume
class c_contact_query_bounds_volume_view
{
public:
	c_contact_query_bounds_volume_view(c_contact_query_bounds_info const *info);

	byte volume_base_and_alignment[0x60];
	real lower[k_havok_matrix_lane_count];
	real upper[k_havok_matrix_lane_count];
	struct
	{
		s_contact_body_view **data;
		long size;
		dword capacity_and_flags;
	} overlapping_bodies;
	byte trailing_padding[4];

	static void *operator new(size_t size) { return contact_query_allocate(size); }
};
CHECK_OFFSET(c_contact_query_bounds_volume_view, overlapping_bodies, 0x80);
CHECK_SIZE(c_contact_query_bounds_volume_view, 0x90);
#undef c_contact_query_bounds_volume_view

/* This view of c_contact_query_transform_volume lets callers invoke query_penetrations.
   It tests the placed shape for penetration against the bodies overlapping its bounds,
   starting with the last body in the list. Reports penetrating pairs to the callback.
   The volume must belong to a world. The twelve slots are placeholders for the methods before
   query_penetrations: the destructor and those listed ahead of it by CONTACT_VOLUME_SLOTS in
   contact_volume_slots.h. */
class c_contact_query_dispatch
{
public:
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void kind_slot() = 0;
	virtual void get_bounds_slot() = 0;
	virtual void add_body_slot() = 0;
	virtual void remove_body_slot() = 0;
	virtual void on_overlap_refilter_slot() = 0;
	virtual void cast_bodies_slot() = 0;
	virtual void query_closest_points_slot() = 0;
	virtual void query_penetrations(c_contact_callback *callback) = 0;
};

#endif
