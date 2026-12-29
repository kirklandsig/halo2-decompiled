// @flags /O2 /GL-
// Query volumes notify listeners when bodies leave. A box volume also saves its two
// corners along with the world object's collision settings and properties.
#include "physlib_bounds_description.h"
#include "physlib_overlap_listeners.h"

// Notifies listeners that a body is leaving the volume. Listeners run in reverse registration
// order before removal. They can receive a removal for a body they rejected on entry.
// The flag says whether the body is in the list.
// @retail 0x30af80
void c_physlib_volume_removal_listeners::physlib_volume_notify_body_removal(long body, s_physlib_overlap_membership_flag was_present)
{
	s_physlib_volume_removal_event event;
	event.body = body;
	event.source = this;
	event.was_present = was_present.value;
	for (int i = listener_count - 1; i >= 0; i--)
	{
		c_physlib_overlap_removal_listener *listener = listeners[i];
		if (listener)
		{
			listener->notify(&event);
		}
	}
}

// Copies the box corners, collision settings and properties into the description.
// The caller supplies an empty property list because physlib_world_object_get_description
// appends the volume's properties to it.
// @retail 0x30afc0
void c_physlib_bounds_volume_export_view::physlib_bounds_volume_get_description(c_contact_query_bounds_info *description) const
{
	physlib_world_object_get_description(description);
	description->bounds.minimum = minimum;
	description->bounds.maximum = maximum;
}
