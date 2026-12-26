/* Vehicle query volumes track nearby bodies in a box or around the vehicle's friction points.
   Temporary volumes test whether an object has room to move. */

#ifndef HAVOK_COMPONENT_QUERY_VOLUMES_H
#define HAVOK_COMPONENT_QUERY_VOLUMES_H

#include "base_definitions.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "havok_transform_query_volume.h"

enum
{
	k_havok_query_callback_tag = 0x1a,
	k_havok_query_callback_bytes = 8,
	k_havok_property_size = 8
};

/* The allocator takes the block size and a tag that identifies its use. */
class c_contact_query_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long kind) = 0;
};

/* Records the block size in bytes so the volume can return it to the allocator. */
PRIVATE __forceinline void *contact_query_allocate(long size)
{
	void *block = ((c_contact_query_allocator *)g_havok_memory_allocator)->allocate_block(
		size, k_havok_volume_allocation_tag);
	((c_havok_reference_counted *)block)->allocation_size = (word)size;
	return block;
}

/* Game view of havok_bounds_description.h with hkVector4 corners. It releases the property pairs itself.
   Both descriptions here start with broad phase type 1. The volumes themselves use type 2.
   The box ignores collision_shape.
   For vehicle boxes, collision_filter holds the collision layer in the low 16 bits and the object slot plus one
   in the high 16 bits. */
struct c_contact_query_bounds_info
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_havok_array pairs;
	byte unknown18[8];
	hkVector4 minimum;
	hkVector4 maximum;

	/* Both corners start at the origin. */
	c_contact_query_bounds_info();
	__forceinline ~c_contact_query_bounds_info()
	{
		if (!(pairs.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)pairs.data,
				(pairs.capacity_and_flags & k_havok_array_capacity_mask) * k_havok_property_size,
				k_havok_array_tag);
	}
};

/* The game fills the settings from placed_query_shape.h with its own hkTransform and property array.
   The filter uses the same packing as the box. */
struct c_contact_query_transform_info
{
	long collision_filter;
	void *collision_shape;
	byte broadphase_type;
	byte pad09[3];
	s_havok_array pairs;
	byte unknown18[8];
	hkTransform transform;

	/* Starts with the identity transform. */
	c_contact_query_transform_info();
	__forceinline ~c_contact_query_transform_info()
	{
		if (!(pairs.capacity_and_flags & k_havok_array_unowned_flag))
			g_havok_memory_allocator->release_block((long)pairs.data,
				(pairs.capacity_and_flags & k_havok_array_capacity_mask) * k_havok_property_size,
				k_havok_array_tag);
	}
};

struct s_contact_body_view;

/* havok_bounds_volume.h includes the listeners and owns the overlap list. The game
   only needs the box layout and its own allocation function. */
class c_contact_query_bounds_volume
{
public:
	c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
	byte unknown00[0x60];
	real lower[4];
	real upper[4];
	struct
	{
		s_contact_body_view **data;
		long size;
		dword capacity_and_flags;
	} overlapping_bodies;
	byte pad8c[4];
	static void *operator new(size_t size) { return contact_query_allocate(size); }
};

/* Receives the bodies that a query finds. */
class c_contact_callback
{
public:
	__forceinline c_contact_callback() {}
	__forceinline c_contact_callback(bool initially_found) : found(initially_found) {}
	virtual ~c_contact_callback() {}
	virtual void hit(void const *query, s_contact_body_view const *body) = 0;
	bool found;
	byte unknown05[3];
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			k_havok_query_callback_bytes, k_havok_query_callback_tag);
	}
};

/* Sets found when the root is a rigid body with an entity and the hit shape has no material
   exclusion code. Clear found before reusing the callback for another position. */
class c_contact_presence : public c_contact_callback
{
public:
	__forceinline c_contact_presence() : c_contact_callback(false) {}
	virtual void hit(void const *query, s_contact_body_view const *body);
	// Stack queries keep this extra word to match the original's code. The callback in havok_world.cpp ends at 8 bytes.
	long unknown08;
};

/* Tests the placed shape for penetration against the bodies overlapping its bounds,
   starting with the last body in the list. Reports penetrating pairs to the callback. */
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
	virtual void query(c_contact_callback *callback) = 0;
};

/* The world keeps a reference to each volume while it tracks overlaps. */
class c_contact_query_world
{
public:
	/* Registers overlaps, notifies listeners and returns the volume. */
	void *add(void *volume);

	/* Requires a volume in this world. Reports lost overlaps and notifies listeners before
	   dropping the world's reference. The last volume takes the vacated slot. */
	void remove(void *volume);
};

#endif
