/* A box query volume tracks bodies that overlap an axis-aligned box in the physics world. */

#ifndef HAVOK_BOUNDS_VOLUME_H
#define HAVOK_BOUNDS_VOLUME_H

#include "contact_volume_slots.h"
#include "observed_query_volume.h"
#include "havok_growable_array.h"
#include "havok_overlap_listeners.h"
#include <xmmintrin.h>

#ifndef k_havok_array_unowned_flag
#define k_havok_array_unowned_flag 0x80000000
#endif
#ifndef k_havok_array_capacity_mask
#define k_havok_array_capacity_mask 0x7fffffff
#endif

/* The volume constructor reads the collision filter and both world corners from the description. */
struct c_contact_query_bounds_info
{
	long filter;  /* Vehicle queries put the collision layer in the low 16 bits, the object slot plus one above. */
	char pad_4[0x1c];
	__m128 lower;
	__m128 upper;
};

struct s_havok_bounds_volume_body;
HAVOK_GROWABLE_ARRAY(s_havok_overlaps, s_havok_bounds_volume_body *);

/* The volume keeps the bodies admitted by its listeners and releases owned list storage. */
struct c_query_body_list : public s_havok_overlaps
{
	enum { _havok_memory_tag_array = 0x12 };

	c_query_body_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag;
	}
	~c_query_body_list()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			s_havok_bounds_volume_body **block = data;
			g_havok_block_allocator->release_block(block,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(*block),
				_havok_memory_tag_array);
		}
	}
};

/* The world tracks this volume by its corners and reports bodies as they enter and leave. */
class c_contact_query_bounds_volume : public c_havok_observed_query_volume
{
public:
	enum { _havok_memory_tag_volume = 0x2c, _havok_query_volume_box = 0, k_havok_bounds_corner_count = 2 };

	c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
	REFERENCED_NEW_WITH_RELEASE(_havok_memory_tag_volume, s_havok_volume_allocation_header,
		havok_query_volume_free_block)
	virtual ~c_contact_query_bounds_volume();

	/* Returns the full name length. A name of size bytes or more leaves no terminator.
	   An unnamed volume returns zero and leaves the buffer untouched. A null name removes it. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	virtual void add_referenced_object(unsigned long) {}
	virtual long kind() { return _havok_query_volume_box; }

	/* Writes the lower and upper world corners, in that order. */
	virtual void get_bounds(__m128 *out) const;

	/* Notify listeners before appending. A detected duplicate is always skipped. With checks disabled,
	   listeners receive a false membership flag and an accepted body can appear more than once. */
	virtual void add_body(void *body, bool check_duplicates)
	{
		havok_bounds_volume_add_body((s_havok_bounds_volume_body *)body, check_duplicates);
	}
	void havok_bounds_volume_add_body(s_havok_bounds_volume_body *body, bool check_duplicates);

	/* Notify even for an absent body. Replace the first match with the last body in the list. */
	virtual void remove_body(void *body);
	virtual void slot_9() {}

	union
	{
		struct
		{
			__m128 lower;
			__m128 upper;
		};
		__m128 bounds[k_havok_bounds_corner_count];
	};
	c_query_body_list overlapping_bodies;

	/* Start with the duplicate check's result. Ask listeners from last to first and return their
	   final answer, nonzero to reject the body. */
	int havok_volume_is_overlap_rejected(long body, s_havok_prior_overlap_flag already_present)
	{
		return ((c_havok_overlap_admission_query *)this)->havok_volume_is_overlap_rejected(body,
			already_present);
	}
};

#endif
