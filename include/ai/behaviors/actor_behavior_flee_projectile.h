/* An actor with a projectile stuck to it runs for open ground. */

#ifndef ACTOR_BEHAVIOR_FLEE_PROJECTILE_H
#define ACTOR_BEHAVIOR_FLEE_PROJECTILE_H

#include "base_definitions.h"

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_flee_projectile;

/* This behavior returns NONE when it ends. The obstacle smash trigger always returns NONE so movement
   continues even when the actor strikes. The original reads this value from memory. */
extern short g_actor_behavior_flee_projectile_done;

#endif
