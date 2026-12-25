/* The collision dispatcher handles spheres (4) and boxes (6) in either order. */

#ifndef HAVOK_SPHERE_BOX_REGISTRATION_H
#define HAVOK_SPHERE_BOX_REGISTRATION_H

struct s_havok_collision_dispatcher;

void __cdecl havok_sphere_box_agent_register(s_havok_collision_dispatcher *table);

#endif
