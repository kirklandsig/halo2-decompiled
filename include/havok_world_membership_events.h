/* The world reports membership changes from the last listener to the first. A listener can clear its slot
   during a callback. The world closes the gaps after each event. */

#ifndef HAVOK_WORLD_MEMBERSHIP_EVENTS_H
#define HAVOK_WORLD_MEMBERSHIP_EVENTS_H

struct s_havok_event_listener_groups;

/* The action already belongs to the world, though its island merges may still be pending. */
void __cdecl havok_world_notify_action_inserted(s_havok_event_listener_groups *world, void *action);

/* The world holds a reference to the entity by the time insertion listeners run. */
void __cdecl havok_world_notify_entity_inserted(s_havok_event_listener_groups *world, void *entity);

/* The entity has left the broad phase but still belongs to its island. World listeners run
   before the entity's own listeners, constraints and actions. */
void __cdecl havok_world_notify_entity_removed(s_havok_event_listener_groups *world, void *entity);

/* The world dispatches changes to overlap pairs before either volume event. */
void __cdecl havok_world_notify_volume_inserted(s_havok_event_listener_groups *world, void *volume);

/* The volume still points to its world during the removal callbacks. */
void __cdecl havok_world_notify_volume_removed(s_havok_event_listener_groups *world, void *volume);

/* Both constraint events run while the constraint belongs to its island. */
void __cdecl havok_world_notify_constraint_inserted(s_havok_event_listener_groups *world, void *constraint);

void __cdecl havok_world_notify_constraint_removed(s_havok_event_listener_groups *world, void *constraint);

#endif
