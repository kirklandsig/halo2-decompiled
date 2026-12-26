/* Telling the collision dispatcher which routines handle each pair of shape types. */

#ifndef HAVOK_COLLISION_DISPATCH_H
#define HAVOK_COLLISION_DISPATCH_H

#include "base_definitions.h"

struct s_havok_collision_dispatcher;

/* Enables swept shapes, their collision handlers and the world's contact speed limiter. */
extern byte g_havok_swept_collision_enabled;

/* Registers alternate shape types, then agents. A later registration replaces an earlier one for
   the same pair. Swept shapes get their own handlers when enabled. */
void __fastcall havok_register_collision_agents(s_havok_collision_dispatcher *dispatcher);

#endif
