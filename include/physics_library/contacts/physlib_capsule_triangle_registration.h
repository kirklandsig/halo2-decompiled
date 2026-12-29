/* Registering the functions that handle a capsule and a triangle, in either order, with the collision
   dispatcher. */

#ifndef PHYSLIB_CAPSULE_TRIANGLE_REGISTRATION_H
#define PHYSLIB_CAPSULE_TRIANGLE_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers a separate set of four handlers for each order of the triangle and capsule.
   The triangle is shape type 5 and the capsule is type 7. In order, the handlers create the agent,
   test for overlap, find the closest points and cast along a path. */
void __cdecl physlib_capsule_triangle_agent_register(s_physlib_collision_dispatcher *dispatcher);

#endif
