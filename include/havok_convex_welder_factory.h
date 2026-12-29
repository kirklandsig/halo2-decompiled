/* The convex welder discards edge and vertex contacts hidden by other contacts
   on the child shapes of the second body. */

#ifndef HAVOK_CONVEX_WELDER_FACTORY_H
#define HAVOK_CONVEX_WELDER_FACTORY_H

class c_havok_convex_welder;

/* Create a convex welder whose child agents share the contact manager.
   The bodies and collision input are unused. */
c_havok_convex_welder *__cdecl havok_convex_welder_create(
	long first_side, long second_side, long collision_input, long contact_manager);

#endif
