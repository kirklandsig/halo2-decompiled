/* When game time advances, update the sounds around the listeners, including loops attached to objects. */

#ifndef SOUND_FRAME_SOURCES_H
#define SOUND_FRAME_SOURCES_H

#include "base_definitions.h"

/* Advances environments and effect tracks by elapsed game seconds. Chooses what lowers the other sounds: a
   cutscene, or else a sound that asks for it for a while (ducking). Updates attached loops whose root object
   lies in an audible cluster (a region of the level), frees explicitly controlled loops whose object is gone
   and requests a stop for detached loops that reach their end tick. */
void __stdcall game_looping_sounds_update(real elapsed);

#endif
