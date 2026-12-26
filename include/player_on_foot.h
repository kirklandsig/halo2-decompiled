/* The movement controls turn a player on foot toward the direction of travel. */

#ifndef PLAYER_ON_FOOT_H
#define PLAYER_ON_FOOT_H

#include "base_definitions.h"

/* True for an unparented biped in walking mode with its feet on the ground, even when standing still.
   Returns zero if the player has no unit. */
byte __fastcall player_is_walking(long player_index);

#endif
