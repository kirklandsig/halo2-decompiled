/* Actors with a target join the assault while it is active. A sighting, including a target just lost,
   resets the shared count of ticks without a sighting. Before the reset, a gap longer than the
   limit for a new sighting ends the assault. */

#ifndef ACTOR_BEHAVIOR_GROUP_ASSAULT_H
#define ACTOR_BEHAVIOR_GROUP_ASSAULT_H

struct s_slot_group_handler;

extern s_slot_group_handler g_actor_behavior_group_assault;

#endif
