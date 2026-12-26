/* The first local player's camera determines which background loops and reverbs are heard through
   the surrounding portals. */

#ifndef SOUND_LOOPING_PATHS_H
#define SOUND_LOOPING_PATHS_H

#include "base_definitions.h"

/* Update ambient loops and up to two environments if that camera is active and in a cluster.
   elapsed is in seconds. Clear each local player's previous environment tag and play its exit cue
   if present. The new cue tags stay NONE, so no entry cue plays. */
void __stdcall sound_listener_update_environments(real elapsed);

#endif
