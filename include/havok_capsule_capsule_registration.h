/* Registering the functions that handle a pair of two capsules with the collision dispatcher. */

#ifndef HAVOK_CAPSULE_CAPSULE_REGISTRATION_H
#define HAVOK_CAPSULE_CAPSULE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Registers four handlers for a pair of capsules, both of shape type 7. In order, they create the pair's agent,
   test for overlap, find the closest points and cast one capsule along a path. */
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *table);

#endif
