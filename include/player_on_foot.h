/* The movement controls turn a player on foot toward the direction of travel. */

#ifndef PLAYER_ON_FOOT_H
#define PLAYER_ON_FOOT_H

#include "base_definitions.h"

/* True for an unparented biped in walking mode that fails the airborne test.
   Standing still and a brief loss of ground contact can both count. Returns zero without a unit. */
byte __fastcall player_is_walking(long player_index);

#endif
