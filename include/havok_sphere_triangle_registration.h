/* The collision dispatcher handles spheres (type 4) and triangles (type 5) in either order. */

#ifndef HAVOK_SPHERE_TRIANGLE_REGISTRATION_H
#define HAVOK_SPHERE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *table);

#endif
