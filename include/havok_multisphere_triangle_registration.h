/* The collision dispatcher handles triangles (type 5) and multispheres (type 9) in either order. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_REGISTRATION_H
#define HAVOK_MULTISPHERE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Register collision handlers for both orders of a multisphere and a triangle.
   With the triangle first, the cast moves the spheres in the opposite direction.
   With the multisphere first, the generic cast handles the pair. */
void __cdecl havok_multisphere_triangle_agent_register(s_havok_collision_dispatcher *table);

#endif
