// @flags /O2 /GL-
// The physics world sends contact and destruction events to listeners in reverse registration order.
// Each pass skips cleared slots and closes the gaps after the callbacks finish.
#include "havok_event_listeners.h"
#include "havok_world_contact_events.h"

struct s_havok_contact_event_world
{
	char unknown0[0x6c];
	s_havok_event_listener_array destruction_listeners;
	char unknown78[0x3c];
	s_havok_event_listener_array contact_listeners;
};

// A null world field marks all three contact events as world notifications. When an entity
// sends the same event to its own listeners, it puts itself in that field.
// @retail 0x318320
void __cdecl havok_world_notify_contact_created(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot0, event)
}

// @retail 0x3183b0
void __cdecl havok_world_notify_contact_removed(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot1, event)
}

// @retail 0x318440
void __cdecl havok_world_notify_contacts_processed(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot2, event)
}

// Destruction listeners receive the world itself after the bodies and query volumes have left.
// @retail 0x3184d0
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world)
{
	LISTENER_WORLD_315D20_SEND(world->destruction_listeners, slot1, world)
}
