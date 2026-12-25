/* The collision dispatcher uses this welding agent when the wrapped shape comes first in the pair. */

#ifndef HAVOK_REVERSED_WELDER_FACTORY_H
#define HAVOK_REVERSED_WELDER_FACTORY_H

class c_havok_reversed_convex_welder;

/* The agent keeps only the fourth argument, the contact manager it shares with its child agents. */
c_havok_reversed_convex_welder *__cdecl havok_reversed_convex_welder_create(
	long first_side, long second_side, long collision_input, long value);

#endif
