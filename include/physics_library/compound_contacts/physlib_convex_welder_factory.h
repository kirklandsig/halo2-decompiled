/* The convex welder discards edge and vertex contacts hidden by other contacts
   on the child shapes of the second body. */

#ifndef PHYSLIB_CONVEX_WELDER_FACTORY_H
#define PHYSLIB_CONVEX_WELDER_FACTORY_H

class c_physlib_convex_welder;

/* Create a convex welder whose child agents share the contact manager.
   The bodies and collision input are unused. */
c_physlib_convex_welder *__cdecl physlib_convex_welder_create(
	long first_side, long second_side, long collision_input, long contact_manager);

#endif
