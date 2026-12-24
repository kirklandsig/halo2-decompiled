// @flags /O2 /GL-
// Havok (third-party physics library): sending events, stamped with the
// world, to the listeners of one of a world's listener arrays.
#include "havok_event_listeners.h"

// Identifies the receiving entity and tells its listeners about a new contact point.
// @retail 0x315d20
void __cdecl havok_entity_body_report_new_contact(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot0, event)
}

// Identifies the receiving entity and tells its listeners that a contact point is being removed.
// @retail 0x315d90
void __cdecl havok_entity_notify_contact_removed(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot1, event)
}

// Identifies the receiving entity and sends the latest contact results to its listeners.
// @retail 0x315e00
void __cdecl havok_entity_notify_contacts_updated(s_havok_event_listener_groups *world, s_havok_contact_event_header *event)
{
	event->world = world;
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot2, event)
}
