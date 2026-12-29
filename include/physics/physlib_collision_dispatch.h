/* Telling the collision dispatcher which routines handle each pair of shape types. */

#ifndef PHYSLIB_COLLISION_DISPATCH_H
#define PHYSLIB_COLLISION_DISPATCH_H

#include "base_definitions.h"

struct s_physlib_collision_dispatcher;

/* Enables swept shapes, their collision handlers and the world's contact speed limiter. */
extern byte g_physlib_swept_collision_enabled;

/* Registers alternate shape types, then agents. A later registration replaces an earlier one for
   the same pair. Swept shapes get their own handlers when enabled. */
void __fastcall physlib_register_collision_agents(s_physlib_collision_dispatcher *dispatcher);

#endif
