/* The share sightings behavior (type 0x25): actors that search for the same target wait for each other in
   a joint and leave it with the newest sighting and search direction that any of them had. */

#ifndef ACTOR_BEHAVIOR_SHARE_SIGHTINGS_H
#define ACTOR_BEHAVIOR_SHARE_SIGHTINGS_H

struct s_slot_handler_2x;

extern s_slot_handler_2x g_actor_behavior_share_sightings;

#endif
