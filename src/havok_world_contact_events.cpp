// @flags /O2 /GL-
// Havok (third-party physics library): sending events to two more of a
// world's listener arrays: three events that first clear the event's world,
// and one that passes the world itself.
#include "havok_event_listeners.h"

struct s_havok_contact_event_world
{
	char unknown0[0x6c];
	s_havok_event_listener_array destruction_listeners;
	char unknown78[0x3c];
	s_havok_event_listener_array contact_listeners;
};

// Clears the event world pointer and reports a new contact point to world listeners.
// @retail 0x318320
void __cdecl havok_world_notify_contact_created(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot0, event)
}

// Clears the event world pointer and reports a contact point removal to world listeners.
// @retail 0x3183b0
void __cdecl havok_world_notify_contact_removed(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot1, event)
}

// Clears the event world pointer and reports the completed contact query to world listeners.
// @retail 0x318440
void __cdecl havok_world_notify_contacts_processed(s_havok_contact_event_world *world, s_havok_contact_event_header *event)
{
	event->world = 0;
	LISTENER_WORLD_315D20_SEND(world->contact_listeners, slot2, event)
}

// Passes the world to its destruction listeners and removes cleared entries.
// @retail 0x3184d0
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world)
{
	LISTENER_WORLD_315D20_SEND(world->destruction_listeners, slot1, world)
}
