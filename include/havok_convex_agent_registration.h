/* Registers the callbacks that the collision dispatcher uses for pairs of convex shapes. */

#ifndef HAVOK_CONVEX_AGENT_REGISTRATION_H
#define HAVOK_CONVEX_AGENT_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the agent factory, penetration and closest point queries and the shared linear cast
   (a shape sweep along a line) for two convex shapes (type 1). */
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table);

#endif
