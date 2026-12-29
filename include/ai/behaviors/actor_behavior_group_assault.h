/* The whole map shares one assault. ai_assault_update starts and ends it. While it is active,
   actors with a target can attack in melee, evade, take cover or hold position.
   Each sighting resets the shared count of ticks without a sighting. A target just lost still counts.
   On a new sighting, the assault ends before the reset if the count exceeds the AI globals limit
   for a new sighting. */

#ifndef ACTOR_BEHAVIOR_GROUP_ASSAULT_H
#define ACTOR_BEHAVIOR_GROUP_ASSAULT_H

struct s_slot_group_handler;

extern s_slot_group_handler g_actor_behavior_group_assault;

#endif
