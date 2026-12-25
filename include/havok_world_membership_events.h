/* The world reports membership changes to the corresponding listener list from last to first. */

#ifndef HAVOK_WORLD_MEMBERSHIP_EVENTS_H
#define HAVOK_WORLD_MEMBERSHIP_EVENTS_H

struct s_havok_event_listener_groups;

/* The action already belongs to the world, though its island merges may still be pending. */
void __cdecl havok_world_notify_action_inserted(s_havok_event_listener_groups *world, void *event);

/* The world holds a reference to the entity by the time insertion listeners run. */
void __cdecl havok_world_notify_entity_inserted(s_havok_event_listener_groups *world, void *event);

/* World listeners run before the entity's own listeners, constraints and actions. */
void __cdecl havok_world_notify_entity_removed(s_havok_event_listener_groups *world, void *event);

/* The world dispatches changes to overlap pairs before either volume event. */
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *event);

/* The volume still points to its world during the removal callbacks. */
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *event);

/* Both constraint events run while the constraint belongs to its island. */
void __cdecl havok_world_notify_constraint_inserted(s_havok_event_listener_groups *world, void *event);

void __cdecl havok_world_notify_constraint_removed(s_havok_event_listener_groups *world, void *event);

#endif
