/* The collision dispatcher uses this welding agent when the wrapped shape comes first in the pair. */

#ifndef HAVOK_REVERSED_WELDER_FACTORY_H
#define HAVOK_REVERSED_WELDER_FACTORY_H

class c_havok_reversed_convex_welder;

/* Return a new agent sharing the contact manager. Creation ignores both sides and the collision input. */
c_havok_reversed_convex_welder *__cdecl havok_reversed_convex_welder_create(
	long first_side, long second_side, long collision_input, long contact_manager);

#endif
