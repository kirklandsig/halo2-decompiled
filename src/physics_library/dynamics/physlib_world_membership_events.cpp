// @flags /O2 /GL-
// The world reports membership changes to the corresponding listener list from last to first.
// Listeners can clear their slots during a callback. The world closes the gaps after each event.
#include "physlib_event_listeners.h"
#include "physlib_world_membership_events.h"

// Notifies the world's listeners that an action has joined the world.
// An action runs on a list of bodies at each simulation step.
// An island is a group of bodies simulated together. If the action works on bodies
// in different movable islands, the world may still have to merge those islands.
// @retail 0x318010
void __cdecl physlib_world_notify_action_inserted(s_physlib_event_listener_groups *world, void *action)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->action_listeners, contacts_updated_or_membership_changed, action)
}

// Notifies the world's listeners that an entity has joined the world.
// The world already holds a reference to the entity.
// @retail 0x318080
void __cdecl physlib_world_notify_entity_inserted(s_physlib_event_listener_groups *world, void *entity)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->entity_listeners, entity_added_or_constraint_removed, entity)
}

// Notifies the world's listeners that an entity is leaving the world.
// They run before the entity's own listeners, constraints and actions.
// @retail 0x3180f0
void __cdecl physlib_world_notify_entity_removed(s_physlib_event_listener_groups *world, void *entity)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->entity_listeners, contacts_updated_or_membership_changed, entity)
}

// Notifies the world's listeners that a query volume has joined the world.
// The world dispatches changes to overlap pairs before either volume event.
// @retail 0x318160
void __cdecl physlib_world_notify_volume_inserted(s_physlib_event_listener_groups *world, void *volume)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->volume_listeners, contacts_updated_or_membership_changed, volume)
}

// Notifies the world's listeners that a query volume is leaving the world.
// The volume still points to its world during the removal callbacks.
// @retail 0x3181d0
void __cdecl physlib_world_notify_volume_removed(s_physlib_event_listener_groups *world, void *volume)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->volume_listeners, contact_removed_or_volume_removed_or_world_destroyed,
		volume)
}

// Notifies the world's listeners that a constraint has joined its island.
// Both insertion and removal listeners run while the constraint belongs to its island.
// @retail 0x318240
void __cdecl physlib_world_notify_constraint_inserted(s_physlib_event_listener_groups *world, void *constraint)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->constraint_or_contact_listeners, contacts_updated_or_membership_changed, constraint)
}

// @retail 0x3182b0
void __cdecl physlib_world_notify_constraint_removed(s_physlib_event_listener_groups *world, void *constraint)
{
	PHYSLIB_NOTIFY_EVENT_LISTENERS(world->constraint_or_contact_listeners, entity_added_or_constraint_removed,
		constraint)
}
