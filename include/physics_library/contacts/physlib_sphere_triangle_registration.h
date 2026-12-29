/* Registration of sphere and triangle collision handlers with the dispatcher. */

#ifndef PHYSLIB_SPHERE_TRIANGLE_REGISTRATION_H
#define PHYSLIB_SPHERE_TRIANGLE_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Registers the agent factory and the overlap, closest point and cast queries for a sphere and a triangle
   in both orders. With the triangle first, the cast reverses the direction of travel. */
void __cdecl physlib_sphere_triangle_agent_register(s_physlib_collision_dispatcher *table);

#endif
