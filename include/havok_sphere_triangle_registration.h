/* Registration of sphere and triangle collision handlers with the dispatcher. */

#ifndef HAVOK_SPHERE_TRIANGLE_REGISTRATION_H
#define HAVOK_SPHERE_TRIANGLE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers the agent factory and the overlap, closest point and cast queries for a sphere and a triangle
   in both orders. With the triangle first, the cast reverses the direction of travel. */
void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *table);

#endif
