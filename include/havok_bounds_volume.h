#ifndef HAVOK_BOUNDS_VOLUME_H
#define HAVOK_BOUNDS_VOLUME_H
// Havok (third-party physics library): the axis-aligned box volume that contact queries add to the physics
// world to learn which bodies are in it, and the description it is built from.
#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "havok_growable_array.h"
#include "havok_overlap_listeners.h"
#include <xmmintrin.h>

// the description of a box volume: its collision filter value and its two corners
struct c_contact_query_bounds_info
{
	long filter;
	char pad_4[0x1c];
	__m128 lower;
	__m128 upper;
};

struct s_havok_bounds_volume_body;
ELEMENTS_2D91D0(s_havok_overlaps, s_havok_bounds_volume_body *);

// The bodies found in the volume. The top bit of capacity_and_flags says that the list does not own its
// block; 0x12 is the usage tag of the block's memory.
struct c_query_body_list : public s_havok_overlaps
{
	c_query_body_list() { data = 0; size = 0; capacity_and_flags = 0x80000000; }
	~c_query_body_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_bounds_volume_body **block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(*block), 0x12);
		}
	}
};

// The box volume. v1 copies out its registered name, v2 sets the name, v3 gives its type descriptor, and kind
// is 0 for a box volume and 1 for a volume with a shape.
class c_contact_query_bounds_volume : public c_havok_observed_query_volume
{
public:
	c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
	REFERENCED_NEW_WITH_RELEASE(0x2c, s_havok_volume_allocation_header, havok_query_volume_free_block)
	virtual ~c_contact_query_bounds_volume();
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(unsigned long) {}
	virtual long kind() { return 0; }
	virtual void get_bounds(__m128 *out) const;
	virtual void add_body(void *body, bool check) { havok_bounds_volume_add_body((s_havok_bounds_volume_body *)body, check); }
	void havok_bounds_volume_add_body(s_havok_bounds_volume_body *value, bool check);
	virtual void remove_body(void *body);
	virtual void slot_9() {}

	union { struct { __m128 lower; __m128 upper; }; __m128 bounds[2]; };
	c_query_body_list values;
	int havok_volume_is_overlap_rejected(long value, s_havok_prior_overlap_flag flag)
	{
		return ((c_havok_overlap_admission_query *)this)->havok_volume_is_overlap_rejected(value, flag);
	}
};

#endif
