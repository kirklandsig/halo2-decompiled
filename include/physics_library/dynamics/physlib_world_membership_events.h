/* The world reports membership changes from the last listener to the first. A listener can clear its slot
   during a callback. The world closes the gaps after each event. */

#ifndef PHYSLIB_WORLD_MEMBERSHIP_EVENTS_H
#define PHYSLIB_WORLD_MEMBERSHIP_EVENTS_H

struct s_physlib_event_listener_groups;

/* Notify the world's listeners that an action has joined the world.
   An action runs on a list of bodies at each simulation step.
   An island is a group of bodies simulated together. If the action works on bodies
   in different movable islands, the world may still have to merge those islands. */
void __cdecl physlib_world_notify_action_inserted(s_physlib_event_listener_groups *world, void *action);

/* Notify the world's listeners that an entity has joined the world.
   The world already holds a reference to the entity. */
void __cdecl physlib_world_notify_entity_inserted(s_physlib_event_listener_groups *world, void *entity);

/* Notify the world's listeners that an entity is leaving the world.
   The broad phase no longer tracks overlaps with the entity's bounding box.
   The entity still belongs to its island. World listeners run before the entity's own
   listeners, constraints and actions. */
void __cdecl physlib_world_notify_entity_removed(s_physlib_event_listener_groups *world, void *entity);

/* Notify the world's listeners that a query volume has joined the world.
   The world dispatches changes to overlap pairs before either volume event. */
void __cdecl physlib_world_notify_volume_inserted(s_physlib_event_listener_groups *world, void *volume);

/* Notify the world's listeners that a query volume is leaving the world.
   The volume still points to its world during the removal callbacks. */
void __cdecl physlib_world_notify_volume_removed(s_physlib_event_listener_groups *world, void *volume);

/* Notify the world's listeners that a constraint has joined its island.
   Both insertion and removal listeners run while the constraint belongs to its island. */
void __cdecl physlib_world_notify_constraint_inserted(s_physlib_event_listener_groups *world, void *constraint);

void __cdecl physlib_world_notify_constraint_removed(s_physlib_event_listener_groups *world, void *constraint);

#endif
