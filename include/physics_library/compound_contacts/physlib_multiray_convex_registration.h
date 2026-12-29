/* The collision dispatcher handles both orders of a convex shape and a multiray shape. */

#ifndef PHYSLIB_MULTIRAY_CONVEX_REGISTRATION_H
#define PHYSLIB_MULTIRAY_CONVEX_REGISTRATION_H

struct s_physlib_collision_dispatcher;

/* Register collision handlers for a convex shape and a multiray shape in both body orders.
   Both orders leave the penetration query empty. Only the convex-first order needs to reverse the cast. */
void __cdecl physlib_multiray_convex_agent_register(s_physlib_collision_dispatcher *dispatcher);

#endif
