/* The inspect behavior (type 0x23): an actor that has lost its target goes to a position that overlooks
   the place where the target is believed to be, or to a corner from which it can peek at it. */

#ifndef ACTOR_BEHAVIOR_INSPECT_H
#define ACTOR_BEHAVIOR_INSPECT_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_inspect;

#endif
