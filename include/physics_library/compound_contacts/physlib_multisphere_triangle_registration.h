/* Registers the functions that test a multisphere, one shape made of up to eight spheres, against a triangle.
   The collision dispatcher selects them by the two shape types, _physlib_shape_type_triangle and
   _physlib_shape_type_multisphere, in either order. */

#ifndef PHYSLIB_MULTISPHERE_TRIANGLE_REGISTRATION_H
#define PHYSLIB_MULTISPHERE_TRIANGLE_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Register collision handlers for both orders of a multisphere and a triangle.
   With the triangle first, the cast moves the spheres in the opposite direction.
   With the multisphere first, the generic cast handles the pair. */
void __cdecl physlib_multisphere_triangle_agent_register(s_physlib_collision_dispatcher *dispatcher);

#endif
