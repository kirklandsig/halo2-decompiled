/* Registering the functions that handle a capsule and a triangle, in either order, with the collision
   dispatcher. */

#ifndef HAVOK_CAPSULE_TRIANGLE_REGISTRATION_H
#define HAVOK_CAPSULE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Shape type 5 is the triangle and 7 the capsule. The handlers create the agent of the pair and look for
   penetrations, for closest points and for hits along a path, in that order. */
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
