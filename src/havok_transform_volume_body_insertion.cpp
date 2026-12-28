// @flags /O2 /GL-
// Adds a body to the list of a transform query volume. The volume is a shape with a transform. It lists the
// bodies whose bounds overlap its search box. Its listeners decide whether to accept a body that enters.

#include "havok_transform_query_volume.h"
#include "havok_growable_array.h"
#include "havok_overlap_listeners.h"

// The start of a body's collision record. The rest of the record is not needed here.
struct s_havok_entering_volume_body
{
	long shape; // Address of the body's shape, or zero.
};

HAVOK_GROWABLE_ARRAY(s_havok_transform_volume_bodies, s_havok_entering_volume_body *);

// This view of c_contact_query_transform_volume has the listeners in its base and the list of bodies.
class c_havok_transform_volume_admission : public c_havok_overlap_admission_query
{
public:
	char listener_storage_and_placement[0xc0 - 0x44];
	s_havok_transform_volume_bodies bodies;

	void havok_transform_volume_add_body(s_havok_entering_volume_body *body, bool check_duplicates);
};
CHECK_OFFSET(c_havok_transform_volume_admission, bodies, 0xc0);

// Adds a body if it has a shape and the listeners accept it.
// When duplicate checking is enabled, listeners still hear about an existing body,
// but the volume does not add it again.
// @retail 0x30bab0
void c_havok_transform_volume_admission::havok_transform_volume_add_body(s_havok_entering_volume_body *body, bool check_duplicates)
{
	if (body->shape != 0)
	{
		s_havok_prior_overlap_flag already_present;
		already_present.value = false;
		if (check_duplicates)
		{
			for (long i = 0; i < bodies.size; i++)
			{
				if (bodies.data[i] == body)
				{
					already_present.value = true;
					break;
				}
			}
		}
		// The listeners are asked first, so they hear about a body that is on the list already.
		if (havok_volume_is_overlap_rejected((long)body, already_present) == 0 && !already_present.value)
		{
			bodies.next_slot() = body;
		}
	}
}

// Adds a body through the view that has both the listeners and the list of bodies.
void c_contact_query_transform_volume::add_body(void *body, bool check_duplicates)
{
	((c_havok_transform_volume_admission *)this)->havok_transform_volume_add_body(
		(s_havok_entering_volume_body *)body, check_duplicates);
}
