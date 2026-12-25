/* The collision dispatcher handles both orders of a convex shape (type 1) and a multiray shape (type 12). */

#ifndef HAVOK_MULTIRAY_CONVEX_REGISTRATION_H
#define HAVOK_MULTIRAY_CONVEX_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Both orders leave the penetration query empty. Only the convex-first order needs to reverse the cast. */
void __cdecl havok_multiray_convex_agent_register(s_havok_collision_dispatcher *table);

#endif
