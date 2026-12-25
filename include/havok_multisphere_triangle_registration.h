/* The collision dispatcher handles triangles (type 5) and multispheres (type 9) in either order. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_REGISTRATION_H
#define HAVOK_MULTISPHERE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* The triangle-first order needs a reversed cast. The multisphere-first order uses the generic cast. */
void __cdecl havok_multisphere_triangle_agent_register(s_havok_collision_dispatcher *table);

#endif
