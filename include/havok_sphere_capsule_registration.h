/* The dispatcher handles contacts, overlaps, closest points and casts between a sphere and a capsule. */

#ifndef HAVOK_SPHERE_CAPSULE_REGISTRATION_H
#define HAVOK_SPHERE_CAPSULE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Register both orders. With the capsule first, the cast reverses the direction of travel. */
void __cdecl havok_sphere_capsule_agent_register(s_havok_collision_dispatcher *table);

#endif
