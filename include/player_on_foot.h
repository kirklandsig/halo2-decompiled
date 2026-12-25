/* Tells whether a player is walking, for the code that turns the facing of the player to the movement. */

#ifndef PLAYER_ON_FOOT_H
#define PLAYER_ON_FOOT_H

#include "base_definitions.h"

// Standing still also counts. A rider or airborne biped never does.
byte __fastcall player_is_walking(long player_index);

#endif
