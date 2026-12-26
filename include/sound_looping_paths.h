/* The first local player's camera determines which background loops and reverbs are heard through
   the surrounding portals. */

#ifndef SOUND_LOOPING_PATHS_H
#define SOUND_LOOPING_PATHS_H

#include "base_definitions.h"

/* Updates ambient loops and up to two environments if that camera is active and in a cluster.
   elapsed is in seconds. The environments' entry and exit sounds never play: they would follow an
   environment tag stored for each local player, which starts at NONE and stays there. */
void __stdcall sound_listener_update_environments(real elapsed);

#endif
