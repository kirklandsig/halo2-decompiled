// @flags /O2 /GL-
// The physics world sends contact and destruction events to listeners in reverse registration order.
// Each pass skips cleared slots and closes the gaps after the callbacks finish.
#include "physlib_event_listeners.h"
#include "physlib_world_contact_events.h"

// A partial view of c_physlib_world with its destruction and contact listener lists.
struct s_physlib_contact_event_world
{
	char unknown0[0x6c];
	s_physlib_event_listener_array destruction_listeners;
	char unknown78[0x3c];
	s_physlib_event_listener_array contact_listeners;
};

// Notifies the world's listeners of a new contact. A null receiving_entity identifies
// the world notification. Each body then sets this field before its own callbacks.
// @retail 0x318320
void __cdecl physlib_world_notify_contact_created(s_physlib_contact_event_world *world,
	s_physlib_contact_event_header *event)
{
	event->receiving_entity = 0;
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->contact_listeners, contact_added, event)
}

// @retail 0x3183b0
void __cdecl physlib_world_notify_contact_removed(s_physlib_contact_event_world *world,
	s_physlib_contact_event_header *event)
{
	event->receiving_entity = 0;
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->contact_listeners, contact_removed_or_volume_removed_or_world_destroyed,
		event)
}

// Notifies the world's listeners that a contact manager has processed its pair of bodies.
// The manager counts its processing calls and reports only when the countdown expires.
// @retail 0x318440
void __cdecl physlib_world_notify_contacts_processed(s_physlib_contact_event_world *world, s_physlib_contact_event_header *event)
{
	event->receiving_entity = 0;
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->contact_listeners, contacts_updated_or_membership_changed, event)
}

// Notifies the world's destruction listeners that the world is being destroyed.
// Each listener receives the world itself after the bodies and query volumes have left.
// @retail 0x3184d0
void __cdecl physlib_world_notify_destruction(s_physlib_contact_event_world *world)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->destruction_listeners, contact_removed_or_volume_removed_or_world_destroyed, world)
}
