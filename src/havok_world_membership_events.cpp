// @flags /O2 /GL-
// The world reports membership changes to the corresponding listener list from last to first.
// Listeners can clear their slots during a callback. The world closes the gaps after each event.
#include "havok_event_listeners.h"
#include "havok_world_membership_events.h"

// The action already belongs to the world, though its island merges may still be pending.
// @retail 0x318010
void __cdecl havok_world_notify_action_inserted(s_havok_event_listener_groups *world, void *action)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->action_listeners, slot2, action)
}

// The world holds a reference to the entity by the time insertion listeners run.
// @retail 0x318080
void __cdecl havok_world_notify_entity_inserted(s_havok_event_listener_groups *world, void *entity)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->entity_listeners, slot3, entity)
}

// World listeners run before the entity's own listeners, constraints and actions.
// @retail 0x3180f0
void __cdecl havok_world_notify_entity_removed(s_havok_event_listener_groups *world, void *entity)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->entity_listeners, slot2, entity)
}

// The world dispatches changes to overlap pairs before either volume event.
// @retail 0x318160
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *volume)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->volume_listeners, slot2, volume)
}

// The volume still points to its world during the removal callbacks.
// @retail 0x3181d0
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *volume)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->volume_listeners, slot1, volume)
}

// Both constraint events run while the constraint belongs to its island. At offset 0x60
// the world stores constraint listeners and an entity stores contact listeners.
// @retail 0x318240
void __cdecl havok_world_notify_constraint_inserted(s_havok_event_listener_groups *world, void *constraint)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->constraint_or_contact_listeners, slot2, constraint)
}

// @retail 0x3182b0
void __cdecl havok_world_notify_constraint_removed(s_havok_event_listener_groups *world, void *constraint)
{
	HAVOK_NOTIFY_EVENT_LISTENERS(world->constraint_or_contact_listeners, slot3, constraint)
}
