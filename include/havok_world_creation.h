/* The game creates a physics world for the loaded BSP before adding the level and object bodies. */

#ifndef HAVOK_WORLD_CREATION_H
#define HAVOK_WORLD_CREATION_H

/* The world starts with zero gravity and extends 64 world units past each face of the BSP bounds. The game
   doubles the default solver iteration count and reduces the contact distances. It installs collision filters
   and agents, then adds the speed limiter and island listener if enabled. */
void __fastcall havok_world_create();

#endif
