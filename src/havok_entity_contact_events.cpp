// @flags /O2 /GL-
// Each body notifies its listeners when contacts are added, removed or updated.
// Both bodies share the event. Each sets receiving_entity before calling its listeners in reverse order.
// Listeners can remove themselves during a callback, and empty slots are removed after delivery.

#include "havok_event_listeners.h"
#include "havok_entity_contact_events.h"

// Other listener lists use the same slots for different events.
#define HAVOK_CONTACT_ADDED_SLOT contact_added
#define HAVOK_CONTACT_REMOVED_SLOT contact_removed_or_volume_removed_or_world_destroyed
#define HAVOK_CONTACTS_UPDATED_SLOT contacts_updated_or_membership_changed

// Reports the new contact to the receiving body's listeners.
// @retail 0x315d20
void __cdecl havok_entity_body_report_new_contact(s_havok_event_listener_groups *entity, s_havok_contact_event_header *event)
{
	event->receiving_entity = entity;
	HAVOK_NOTIFY_EVENT_LISTENERS(entity->constraint_or_contact_listeners, HAVOK_CONTACT_ADDED_SLOT, event)
}

// Notifies this body that a contact has ended.
// @retail 0x315d90
void __cdecl havok_entity_notify_contact_removed(s_havok_event_listener_groups *entity, s_havok_contact_event_header *event)
{
	event->receiving_entity = entity;
	HAVOK_NOTIFY_EVENT_LISTENERS(entity->constraint_or_contact_listeners, HAVOK_CONTACT_REMOVED_SLOT, event)
}

// Sends the updated contacts to this body's listeners.
// @retail 0x315e00
void __cdecl havok_entity_notify_contacts_updated(s_havok_event_listener_groups *entity, s_havok_contact_event_header *event)
{
	event->receiving_entity = entity;
	HAVOK_NOTIFY_EVENT_LISTENERS(entity->constraint_or_contact_listeners, HAVOK_CONTACTS_UPDATED_SLOT, event)
}
