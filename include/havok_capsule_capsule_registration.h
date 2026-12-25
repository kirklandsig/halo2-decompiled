/* Registering the functions that handle a pair of two capsules with the collision dispatcher. */

#ifndef HAVOK_CAPSULE_CAPSULE_REGISTRATION_H
#define HAVOK_CAPSULE_CAPSULE_REGISTRATION_H

struct s_havok_collision_dispatcher;

/* Shape type 7 denotes a capsule. The four slots select agent creation, overlap testing, closest points
   and casting along a path, respectively. */
void __cdecl havok_capsule_capsule_agent_register(s_havok_collision_dispatcher *table);

#endif
