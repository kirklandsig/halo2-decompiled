/* Registering the functions that handle a capsule and a triangle, in either order, with the collision
   dispatcher. */

#ifndef HAVOK_CAPSULE_TRIANGLE_REGISTRATION_H
#define HAVOK_CAPSULE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers four handlers for a triangle and a capsule in both orders.
   The triangle is shape type 5 and the capsule is type 7. In order, the handlers create the agent,
   test for overlap, find the closest points and cast along a path. */
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *dispatcher);

#endif
