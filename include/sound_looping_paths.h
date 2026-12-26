/* The first local player's camera determines which background loops and reverbs are heard through
   the surrounding portals. */

#ifndef SOUND_LOOPING_PATHS_H
#define SOUND_LOOPING_PATHS_H

#include "base_definitions.h"

/* Update ambient loops and up to two environments if that camera is active and in a cluster.
   elapsed is in seconds. Play exit and entry cues when the listener's environment changes. */
void __stdcall sound_listener_update_environments(real elapsed);

#endif
