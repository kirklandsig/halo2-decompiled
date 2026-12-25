/* The convex welding agent filters contacts with the child shapes of the second body. */

#ifndef HAVOK_CONVEX_WELDER_FACTORY_H
#define HAVOK_CONVEX_WELDER_FACTORY_H

class c_havok_convex_welder;

/* The fourth argument supplies the contact manager shared by the child agents. */
c_havok_convex_welder *__cdecl havok_convex_welder_create(
	long first_side, long second_side, long collision_input, long value);

#endif
