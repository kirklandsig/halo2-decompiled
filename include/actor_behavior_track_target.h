/* Tracking a target that is out of sight (behavior 0x24): the actor goes to where the target was last
   known to be, or to a point picked to investigate, looks around there and calls out what it finds. */

#ifndef ACTOR_BEHAVIOR_TRACK_TARGET_H
#define ACTOR_BEHAVIOR_TRACK_TARGET_H

struct s_slot_handler_2;

extern s_slot_handler_2 g_actor_behavior_track_target;

#endif
