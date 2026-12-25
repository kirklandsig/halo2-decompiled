/* Passes the death and the removal of a creature on to the group that controls it. */

#ifndef CREATURE_CONTROLLER_EVENTS_H
#define CREATURE_CONTROLLER_EVENTS_H

/* Takes a deleted creature out of its swarm or flock. */
void __fastcall creature_controller_on_object_deleted(long object_index);

#endif
