/* Register contact welding between a convex shape and a wrapped tree in both body orders.
   Welding discards edge and vertex contacts hidden by other contacts on the tree's child shapes. */

#ifndef HAVOK_CONVEX_WELDER_REGISTRATION_H
#define HAVOK_CONVEX_WELDER_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers a welding agent factory and penetration, closest point and sweep queries for each body order.
   An agent is the object that keeps what is known of a pair of shapes from one step to the next.
   The dispatcher uses the reversed callbacks when the wrapper around the tree comes first. */
void __cdecl havok_convex_welder_register(s_havok_collision_dispatcher *table);

#endif
