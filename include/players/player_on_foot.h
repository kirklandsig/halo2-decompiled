/* Whether a player goes on foot. The movement controls then turn the body so that it faces forward, backward
   or sideways along the direction of travel (unit_snap_facing_to_axis). */

#ifndef PLAYER_ON_FOOT_H
#define PLAYER_ON_FOOT_H

#include "base_definitions.h"

/* True for an unparented biped in walking mode that fails the airborne test.
   Standing still and a brief loss of ground contact can both count. Returns zero without a unit. */
byte __fastcall player_is_walking(long player_index);

#endif
