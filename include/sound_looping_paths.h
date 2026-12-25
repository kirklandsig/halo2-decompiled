/* The sounds of the surroundings. */

#ifndef SOUND_LOOPING_PATHS_H
#define SOUND_LOOPING_PATHS_H

#include "base_definitions.h"

/* Updates ambient loops and up to two environments from the first local player's active camera. elapsed is
   in seconds. */
void __stdcall sound_listener_update_environments(real elapsed);

#endif
