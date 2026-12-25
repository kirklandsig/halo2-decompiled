/* Tells whether a player is walking, for the code that turns the facing of the player to the movement. */

#ifndef PLAYER_ON_FOOT_H
#define PLAYER_ON_FOOT_H

#include "base_definitions.h"

/* Tells whether the player has a biped that stands or walks on its own: it has no parent object, is in
   state 1 and is not in the air. */
byte __fastcall player_is_walking(long player_index);

#endif
