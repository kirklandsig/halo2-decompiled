/* The sphere pair agent and the dispatcher's direct query report overlapping spheres. */

#ifndef HAVOK_SPHERE_SPHERE_PENETRATIONS_H
#define HAVOK_SPHERE_SPHERE_PENETRATIONS_H

struct s_havok_collision_dispatcher;

/* Shape type 4 denotes a sphere, so one registration covers both orders of the pair. */
void __cdecl havok_sphere_sphere_agent_register(s_havok_collision_dispatcher *table);

#endif
