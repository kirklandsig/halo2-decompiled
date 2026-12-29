/* The game creates a physics world for the loaded BSP before adding the level and object bodies. */

#ifndef PHYSLIB_WORLD_CREATION_H
#define PHYSLIB_WORLD_CREATION_H

/* Sets g_physics_simulation_world to a world with zero gravity and eight solver iterations.
   Its bounds extend 64 world units past each face of the BSP. Six query volumes detect bodies leaving
   those bounds. The game installs collision filters and agents, then adds the speed limiter if swept
   collision is enabled and the island listener if its own switch is enabled. */
void __fastcall physlib_world_create();

#endif
