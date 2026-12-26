/* The game allocates query volumes itself, then hands them to the physics world and reads the bodies
   that overlap them. */

#ifndef HAVOK_QUERY_VOLUME_ACCESS_H
#define HAVOK_QUERY_VOLUME_ACCESS_H

#include "base_definitions.h"
#include "havok_components.h"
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

	byte unknown00[0x60];
	real lower[4];
	real upper[4];
	struct
	{
		s_contact_body_view **data;
		long size;
		dword capacity_and_flags;
	} overlapping_bodies;
	byte unknown8c[4];

	static void *operator new(size_t size) { return contact_query_allocate(size); }
};
CHECK_OFFSET(c_contact_query_bounds_volume_view, overlapping_bodies, 0x80);
CHECK_SIZE(c_contact_query_bounds_volume_view, 0x90);
#undef c_contact_query_bounds_volume_view

/* Tests the placed shape for penetration against the bodies overlapping its bounds,
   starting with the last body in the list. Reports penetrating pairs to the callback.
   The volume must belong to a world. The twelve slots are placeholders for the methods before
   query_penetrations: the destructor and those listed ahead of it by CONTACT_VOLUME_SLOTS in
   contact_volume_slots.h. */
class c_contact_query_dispatch
{
public:
	virtual void slot00() = 0;
	virtual void slot01() = 0;
	virtual void slot02() = 0;
	virtual void slot03() = 0;
	virtual void slot04() = 0;
	virtual void slot05() = 0;
	virtual void slot06() = 0;
	virtual void slot07() = 0;
	virtual void slot08() = 0;
	virtual void slot09() = 0;
	virtual void slot0a() = 0;
	virtual void slot0b() = 0;
	virtual void query_penetrations(c_contact_callback *callback) = 0;
};

#endif
