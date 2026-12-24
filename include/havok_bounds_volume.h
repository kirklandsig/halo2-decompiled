#ifndef CONTACT_QUERY_BOUNDS_30B480_H
#define CONTACT_QUERY_BOUNDS_30B480_H
// Havok (third-party physics library): the axis-aligned box volume that
// contact queries add to the world, and what it is built from.
#include "contact_volume_slots.h"
#include "listened_object_315950.h"
#include "growable_array_2d91d0.h"
#include "listeners_30af20.h"
#include <xmmintrin.h>


struct c_contact_query_bounds_info
{
	long filter;
	char pad_4[0x1c];
	__m128 lower;
	__m128 upper;
};

struct value_30b2a0;
ELEMENTS_2D91D0(s_havok_overlaps, value_30b2a0 *);

struct c_query_body_list : public s_havok_overlaps
{
	c_query_body_list() { data = 0; size = 0; capacity_and_flags = 0x80000000; }
	~c_query_body_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			value_30b2a0 **block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(*block), 0x12);
		}
	}
};

// The bounds, followed by the array of reported bodies, follow the listened object.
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
	virtual void add_body(void *body, bool check) { havok_bounds_volume_add_body((value_30b2a0 *)body, check); }
	void havok_bounds_volume_add_body(value_30b2a0 *value, bool check);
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
