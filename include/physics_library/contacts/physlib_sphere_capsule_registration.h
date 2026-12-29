/* The dispatcher handles contacts, overlaps, closest points and casts between a sphere and a capsule. */

#ifndef PHYSLIB_SPHERE_CAPSULE_REGISTRATION_H
#define PHYSLIB_SPHERE_CAPSULE_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Register both orders. With the capsule first, the cast reverses the direction of travel. */
void __cdecl physlib_sphere_capsule_agent_register(s_physlib_collision_dispatcher *table);

#endif
