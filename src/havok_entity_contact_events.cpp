// @flags /O2 /GL-
// The field named world points to the entity whose contact listeners are being called.
// The last listener in the array runs first.
// Listeners can remove themselves during a callback, and empty slots are removed after delivery.

#include "havok_event_listeners.h"
#include "havok_entity_contact_events.h"

// @retail 0x315d20
void __cdecl havok_entity_body_report_new_contact(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot0, event)
}

// @retail 0x315d90
void __cdecl havok_entity_notify_contact_removed(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot1, event)
}

// @retail 0x315e00
void __cdecl havok_entity_notify_contacts_updated(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot2, event)
}
