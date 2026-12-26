/* The dispatcher uses these callbacks for pairs of convex shapes. */

#ifndef HAVOK_CONVEX_AGENT_REGISTRATION_H
#define HAVOK_CONVEX_AGENT_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the factory, penetration and closest point queries and the shared linear cast for
   two convex shapes (type 1). */
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table);

#endif
