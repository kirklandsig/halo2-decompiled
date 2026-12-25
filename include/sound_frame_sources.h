/* The part of the sound update that follows the game: listeners, ambience, sound effects and the looping
   sounds of objects. */

#ifndef SOUND_FRAME_SOURCES_H
#define SOUND_FRAME_SOURCES_H

#include "base_definitions.h"

/* Each frame with positive elapsed game time in seconds selects ambience 0 for a cutscene, otherwise 1
   through ducking_end_time or NONE afterward. */
void __stdcall game_looping_sounds_update(real elapsed);

#endif
