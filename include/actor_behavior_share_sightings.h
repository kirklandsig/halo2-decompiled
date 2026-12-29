/* Actors searching for the same target share the search mode and investigation point from the latest
   detection and the search direction from the latest detection with a nonzero direction. */

#ifndef ACTOR_BEHAVIOR_SHARE_SIGHTINGS_H
#define ACTOR_BEHAVIOR_SHARE_SIGHTINGS_H

struct s_slot_joint_action_handler;

extern s_slot_joint_action_handler g_actor_behavior_share_sightings;

#endif
