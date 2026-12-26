/* Each game frame updates the sounds around the listeners, including loops attached to objects. */

#ifndef SOUND_FRAME_SOURCES_H
#define SOUND_FRAME_SOURCES_H

#include "base_definitions.h"

/* Advance environments and effect tracks by elapsed game seconds. Cutscenes take precedence over
   temporary ducking. Update object loops in audible clusters and stop expired detached loops. */
void __stdcall game_looping_sounds_update(real elapsed);

#endif
