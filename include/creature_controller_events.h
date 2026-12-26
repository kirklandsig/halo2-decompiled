/* Removing a deleted creature from the group that controlled it. */

#ifndef CREATURE_CONTROLLER_EVENTS_H
#define CREATURE_CONTROLLER_EVENTS_H

/* Notifies the swarm or flock. Other controller types need no cleanup here. */
void __fastcall creature_controller_on_object_deleted(long object_index);

#endif
