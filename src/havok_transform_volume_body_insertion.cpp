// @flags /O2 /GL-
#include "havok_transform_query_volume.h"
// Havok (third-party physics library): adds an item to an object's list,
// unless the item is empty, a listener objects or (when asked to check) it is
// there already.
#include "havok_growable_array.h"
#include "havok_overlap_listeners.h"

struct s_havok_entering_volume_body
{
	long geometry;
};

ELEMENTS_2D91D0(s_havok_transform_volume_bodies, s_havok_entering_volume_body *);

class c_havok_transform_volume_admission : public c_havok_overlap_admission_query
{
public:
	char unknown44[0xc0 - 0x44];
	s_havok_transform_volume_bodies items;

	void havok_transform_volume_add_body(s_havok_entering_volume_body *item, bool check);
};

// Adds a body with a shape if it passes the optional duplicate check and the listeners accept it.
// @retail 0x30bab0
void c_havok_transform_volume_admission::havok_transform_volume_add_body(s_havok_entering_volume_body *item, bool check)
{
	if (item->geometry != 0)
	{
		s_havok_prior_overlap_flag found;
		found.value = false;
		if (check)
		{
			for (long i = 0; i < items.size; i++)
			{
				if (items.data[i] == item)
				{
					found.value = true;
					break;
				}
			}
		}
		if (havok_volume_is_overlap_rejected((long)item, found) == 0 && !found.value)
		{
			items.next_slot() = item;
		}
	}
}

void c_contact_query_transform_volume::add_body(void *item, bool check)
{
	((c_havok_transform_volume_admission *)this)->havok_transform_volume_add_body((s_havok_entering_volume_body *)item, check);
}
