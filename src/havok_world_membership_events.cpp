// @flags /O2 /GL-
// Havok (third-party physics library): sending events to the listeners of
// each of a world's four listener arrays.
#include "havok_event_listeners.h"

// Tells world listeners that an action has joined the world and removes cleared listeners.
// @retail 0x318010
void __cdecl havok_world_notify_action_inserted(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->action_listeners, slot2, event)
}

// Tells world listeners that an entity has joined the world and removes cleared listeners.
// @retail 0x318080
void __cdecl havok_world_notify_entity_inserted(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->entity_listeners, slot3, event)
}

// Tells world listeners that an entity is leaving the world and removes cleared listeners.
// @retail 0x3180f0
void __cdecl havok_world_notify_entity_removed(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->entity_listeners, slot2, event)
}

// Notifies world listeners after an overlap volume is added and removes cleared listeners.
// @retail 0x318160
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->volume_listeners, slot2, event)
}

// Notifies world listeners before the world releases an overlap volume and removes cleared listeners.
// @retail 0x3181d0
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->volume_listeners, slot1, event)
}

// Tells world listeners that a constraint has joined an island and removes cleared listeners.
// @retail 0x318240
void __cdecl havok_world_notify_constraint_inserted(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot2, event)
}

// Notifies world listeners before a constraint leaves its owner and removes cleared listeners.
// @retail 0x3182b0
void __cdecl havok_world_notify_constraint_removed(s_havok_event_listener_groups *world, void *event)
{
	LISTENER_WORLD_315D20_SEND(world->constraint_or_contact_listeners, slot3, event)
}
