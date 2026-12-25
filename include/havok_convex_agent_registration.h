/* The dispatcher uses these callbacks for pairs of convex shapes. */

#ifndef HAVOK_CONVEX_AGENT_REGISTRATION_H
#define HAVOK_CONVEX_AGENT_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Shape type 1 on both sides selects the convex pair handlers. */
void __cdecl havok_convex_agent_register(s_havok_collision_dispatcher *table);

#endif
