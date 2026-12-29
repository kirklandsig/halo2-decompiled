/* Removing a deleted creature from the group that controlled it. */

#ifndef CREATURE_CONTROLLER_EVENTS_H
#define CREATURE_CONTROLLER_EVENTS_H

/* Removes the deleted creature from its swarm or flock. Does nothing if it has no controller. */
void __fastcall creature_controller_on_object_deleted(long object_index);

#endif
