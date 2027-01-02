/* An actor can pause when more than 60 percent of its class (kind of character, such as elite or grunt)
   in its clump (group of nearby teammates) are in a joint search.
   It copies the highest timer across classes and stops when the timer
   passes 1.5 seconds. */

#ifndef ACTOR_BEHAVIOR_GROUP_PAUSE_H
#define ACTOR_BEHAVIOR_GROUP_PAUSE_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_group_pause;

#endif
