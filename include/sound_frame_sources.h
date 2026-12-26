/* When game time advances, update the sounds around the listeners, including loops attached to objects. */

#ifndef SOUND_FRAME_SOURCES_H
#define SOUND_FRAME_SOURCES_H

#include "base_definitions.h"

/* Advance environments and effect tracks by elapsed game seconds. Cutscenes take precedence over
   temporary ducking. Update attached loops whose root cluster is audible. Free explicitly controlled
   loops whose object is gone and request a stop for detached loops that reach their end tick. */
void __stdcall game_looping_sounds_update(real elapsed);

#endif
