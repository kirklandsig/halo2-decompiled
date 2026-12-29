/* Registers the callbacks that the collision dispatcher uses for pairs of convex shapes. */

#ifndef PHYSLIB_CONVEX_AGENT_REGISTRATION_H
#define PHYSLIB_CONVEX_AGENT_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers the agent factory, penetration and closest point queries and the shared linear cast
   (a shape sweep along a line) for two convex shapes (type 1). */
void __cdecl physlib_convex_agent_register(s_physlib_collision_dispatcher *table);

#endif
