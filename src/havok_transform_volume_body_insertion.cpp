// @flags /O2 /GL-
// The transform query volume asks its listeners whether to accept a body that enters the volume.

#include "havok_transform_query_volume.h"
#include "havok_growable_array.h"
#include "havok_overlap_listeners.h"

struct s_havok_entering_volume_body
{
	long geometry;
};

HAVOK_GROWABLE_ARRAY(s_havok_transform_volume_bodies, s_havok_entering_volume_body *);

class c_havok_transform_volume_admission : public c_havok_overlap_admission_query
{
public:
	char unknown44[0xc0 - 0x44];
	s_havok_transform_volume_bodies items;

	void havok_transform_volume_add_body(s_havok_entering_volume_body *item, bool check_duplicates);
};

// Adds a body if it has a shape and the listeners accept it.
// When duplicate checking is enabled, listeners still hear about an existing body,
// but the volume does not add it again.
// @retail 0x30bab0
void c_havok_transform_volume_admission::havok_transform_volume_add_body(s_havok_entering_volume_body *item, bool check_duplicates)
{
	if (item->geometry != 0)
	{
		s_havok_prior_overlap_flag already_present;
		already_present.value = false;
		if (check_duplicates)
		{
			for (long i = 0; i < items.size; i++)
			{
				if (items.data[i] == item)
				{
					already_present.value = true;
					break;
				}
			}
		}
		if (havok_volume_is_overlap_rejected((long)item, already_present) == 0 && !already_present.value)
		{
			items.next_slot() = item;
		}
	}
}

void c_contact_query_transform_volume::add_body(void *item, bool check_duplicates)
{
	((c_havok_transform_volume_admission *)this)->havok_transform_volume_add_body(
		(s_havok_entering_volume_body *)item, check_duplicates);
}
