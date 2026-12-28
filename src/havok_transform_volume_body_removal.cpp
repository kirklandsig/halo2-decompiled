// @flags /O2 /GL-
// The transform query volume reports departing bodies to its listeners and removes them from its list.

#include "havok_transform_query_volume.h"
#include "havok_overlap_listeners.h"

struct s_havok_departing_volume_body
{
	long shape;
};

class c_havok_transform_volume_overlap_list : public c_havok_volume_removal_listeners
{
public:
	char listener_storage_and_placement[0xc0 - 0x44];
	s_havok_departing_volume_body **entries;
	int entry_count;

	// Sends the body's removal event to listeners from last to first, as havok_volume_notify_body_removal does.
	// Only the case of a body missing from the list comes here.
	// An absent body still triggers an event with was_present set to false.
	void tell_listeners(long body, bool was_present)
	{
		s_havok_volume_removal_event event;
		event.body = body;
		event.source = this;
		event.was_present = was_present;
		for (int i = listener_count - 1; i >= 0; i--)
		{
			c_havok_overlap_removal_listener *listener = listeners[i];
			if (listener)
			{
				listener->notify(&event);
			}
		}
	}

	void havok_transform_volume_remove_body(s_havok_departing_volume_body *entry);
};
CHECK_OFFSET(c_havok_transform_volume_overlap_list, entries, 0xc0);

// Notifies listeners and removes the body's last occurrence from the overlap list.
// Bodies without a shape are ignored. Listeners hear about other bodies even on a miss.
// After notification, the last entry fills the gap.
// @retail 0x30ba20
void c_havok_transform_volume_overlap_list::havok_transform_volume_remove_body(s_havok_departing_volume_body *entry)
{
	if (entry->shape == 0)
	{
		return;
	}
	for (int i = entry_count - 1; i >= 0; i--)
	{
		if (entries[i] == entry)
		{
			havok_volume_notify_body_removal((long)entry, s_havok_overlap_membership_flag(true));
			entry_count--;
			entries[i] = entries[entry_count];
			return;
		}
	}
	tell_listeners((long)entry, false);
}

// Removes a body through the view that exposes both the listeners and the list of body pointers.
void c_contact_query_transform_volume::remove_body(void *entry)
{
	((c_havok_transform_volume_overlap_list *)this)->havok_transform_volume_remove_body((s_havok_departing_volume_body *)entry);
}
