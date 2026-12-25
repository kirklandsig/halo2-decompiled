/* Telling the collision dispatcher which routines handle each pair of shape types. */

#ifndef HAVOK_COLLISION_DISPATCH_H
#define HAVOK_COLLISION_DISPATCH_H

#include "base_definitions.h"

struct s_havok_collision_dispatcher;

/* First says which shape types are handled as others, then registers the collision agents. */
void __fastcall havok_register_collision_agents(s_havok_collision_dispatcher *dispatcher);

extern byte g_havok_swept_collision_enabled;

#endif
