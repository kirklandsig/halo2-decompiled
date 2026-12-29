/* Registers the functions for two spheres with the collision dispatcher, the table that finds the functions
   for two kinds of shapes. One of them makes the agent, which updates the contacts. The others answer
   queries for overlap, closest points and casts. Spheres that just touch do not overlap.
   The header is named after physlib_sphere_sphere_penetrations.cpp, which holds the overlap test and this function. */

#ifndef PHYSLIB_SPHERE_SPHERE_PENETRATIONS_H
#define PHYSLIB_SPHERE_SPHERE_PENETRATIONS_H

struct s_physlib_collision_dispatcher;

/* Tells the dispatcher which functions make an agent for two spheres and answer queries without one. */
void __cdecl physlib_sphere_sphere_agent_register(s_physlib_collision_dispatcher *table);

#endif
