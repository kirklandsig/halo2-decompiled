// @flags /O2 /GL-
// The physics library removes a body from a box query volume's overlap list.

#include "physlib_bounds_volume.h"

// This view of c_contact_query_bounds_volume exposes the removal listeners.
// After the rest of the volume header and the box bounds, overlapping_bodies and count
// are the data and size of the same c_query_body_list. Each body pointer occupies one long.
class c_physlib_bounds_volume_overlap_list : public c_physlib_volume_removal_listeners
{
public:
	char unknown44[0x80 - 0x44];
	long *overlapping_bodies;
	int count;

	void physlib_bounds_volume_remove_body(long body);

	int physlib_bounds_volume_find_body(long body) const
	{
		int body_count = count;
		for (int i = 0; i < body_count; i++)
		{
			if (overlapping_bodies[i] == body)
			{
				return i;
			}
		}
		return NONE;
	}
};
CHECK_OFFSET(c_physlib_bounds_volume_overlap_list, overlapping_bodies, 0x80);
CHECK_OFFSET(c_physlib_bounds_volume_overlap_list, count, 0x84);

// Removes the first matching body from the overlap list and puts the last entry in its place.
// Listeners receive the body's membership flag before removal, even if the body is absent.
// @retail 0x30b0a0
void c_physlib_bounds_volume_overlap_list::physlib_bounds_volume_remove_body(long body)
{
	int index = physlib_bounds_volume_find_body(body);
	physlib_volume_notify_body_removal(body, s_physlib_overlap_membership_flag(index >= 0));
	if (index >= 0)
	{
		count--;
		overlapping_bodies[index] = overlapping_bodies[count];
	}
}

void c_contact_query_bounds_volume::remove_body(void *body)
{
	((c_physlib_bounds_volume_overlap_list *)this)->physlib_bounds_volume_remove_body((long)body);
}
