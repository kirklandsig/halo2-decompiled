/* Updates listeners, sound environments, effect tracks and object loops when game time advances.
   Also chooses whether a cutscene or another sound lowers the volume of the other sounds. */

#ifndef SOUND_FRAME_SOURCES_H
#define SOUND_FRAME_SOURCES_H

#include "base_definitions.h"

/* Updates the listeners and the game's sources of sound for one frame. elapsed, in game seconds, moves the fades of
   the ambient loops and advances the two effect tracks, one for damage to a local player and one for scripts.
   Chooses what lowers the other sounds: a cutscene, or else a sound that asks for it for a while (ducking).
   Updates attached loops whose root object lies in an audible cluster (a region of the level). Frees explicitly
   controlled loops, which the game starts and stops directly, if their object is gone. Requests a stop for
   detached loops, which follow nothing, when they reach their end tick. */
void __stdcall game_looping_sounds_update(real elapsed);

#endif
