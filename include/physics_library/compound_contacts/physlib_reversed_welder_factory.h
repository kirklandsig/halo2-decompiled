/* The collision dispatcher uses this welding agent for a wrapped tree followed by a convex shape.
   Welding discards edge and vertex contacts hidden by other contacts on the tree's child shapes.
   The welder expects the convex shape first, so the agent swaps the two bodies for its queries. */

#ifndef PHYSLIB_REVERSED_WELDER_FACTORY_H
#define PHYSLIB_REVERSED_WELDER_FACTORY_H

class c_physlib_reversed_convex_welder;

/* Return a new agent sharing the contact manager. Creation ignores both sides and the collision input. */
c_physlib_reversed_convex_welder *__cdecl physlib_reversed_convex_welder_create(
	long first_side, long second_side, long collision_input, long contact_manager);

#endif
