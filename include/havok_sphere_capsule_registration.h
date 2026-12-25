/* The collision dispatcher handles spheres (4) and capsules (7) in either order. */

#ifndef HAVOK_SPHERE_CAPSULE_REGISTRATION_H
#define HAVOK_SPHERE_CAPSULE_REGISTRATION_H

struct s_havok_collision_dispatcher;

void __cdecl havok_sphere_capsule_agent_register(s_havok_collision_dispatcher *table);

#endif
