/* A box query volume tracks bodies that overlap an axis-aligned box in the physics world. */

#ifndef PHYSLIB_BOUNDS_VOLUME_H
#define PHYSLIB_BOUNDS_VOLUME_H

#include "contact_volume_slots.h"
#include "physlib_bounds_description.h"
#include "observed_query_volume.h"
#include "physlib_growable_array.h"
#include "physlib_overlap_listeners.h"
#include "physics_allocator.h"
#include <xmmintrin.h>

struct s_physlib_bounds_volume_body;
PHYSLIB_GROWABLE_ARRAY(s_physlib_overlaps, s_physlib_bounds_volume_body *);

/* The list of bodies that the volume's listeners admitted. Its destructor frees the storage if the list owns it. */
struct c_query_body_list : public s_physlib_overlaps
{
	c_query_body_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag;
	}
	~c_query_body_list()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_bounds_volume_body **block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(*block),
				k_physlib_array_block_tag);
		}
	}
};

/* The world tracks this volume by its corners and reports bodies as they enter and leave. */
class c_contact_query_bounds_volume : public c_physlib_observed_query_volume
{
public:
	enum { _physlib_query_volume_box = 0, k_physlib_bounds_corner_count = 2 };

	c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
	PHYSLIB_REFERENCED_NEW(k_physlib_volume_allocation_tag)
	virtual ~c_contact_query_bounds_volume();

	/* copy_name copies the registered name into the buffer and returns its full length.
	   A name of size bytes or more leaves no terminator. An unnamed volume returns zero
	   and leaves the buffer untouched. set_name removes the registered name if passed null. */
	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor();
	virtual void add_referenced_object(unsigned long) {}
	virtual long kind() { return _physlib_query_volume_box; }

	/* Writes the lower and upper world corners, in that order. */
	virtual void get_bounds(__m128 *out) const;

	/* Add a body to the overlap list unless the listeners reject it or the duplicate check finds it.
	   Listeners run before the append. With checks disabled, they receive a false membership flag
	   and an accepted body can appear more than once. */
	virtual void add_body(void *body, bool check_duplicates)
	{
		physlib_bounds_volume_add_body((s_physlib_bounds_volume_body *)body, check_duplicates);
	}
	void physlib_bounds_volume_add_body(s_physlib_bounds_volume_body *body, bool check_duplicates);

	/* Remove the first matching body by putting the last body in its place.
	   Notify listeners before removal, even if the body is absent. */
	virtual void remove_body(void *body);
	/* The world can call this between the removals and the additions when it rechecks overlaps after a filter change.
	   No volume in the game does anything here. */
	virtual void on_overlap_refilter() {}

	union
	{
		struct
		{
			__m128 lower;
			__m128 upper;
		};
		__m128 bounds[k_physlib_bounds_corner_count];
	};
	c_query_body_list overlapping_bodies;

	/* Ask the listeners whether to reject the body and return their final answer, nonzero to reject.
	   The initial answer comes from the duplicate check. Listeners run from last to first. */
	int physlib_volume_is_overlap_rejected(long body, s_physlib_prior_overlap_flag already_present)
	{
		return ((c_physlib_overlap_admission_query *)this)->physlib_volume_is_overlap_rejected(body,
			already_present);
	}
};

CHECK_OFFSET(c_contact_query_bounds_volume, overlapping_bodies, 0x80);
CHECK_SIZE(c_contact_query_bounds_volume, 0x90);

#endif
