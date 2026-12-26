/* The game makes room for a new physics entity and can request that it start asleep. */

#ifndef HAVOK_ENTITY_INSERTION_H
#define HAVOK_ENTITY_INSERTION_H

/* Adds an entity to the physics world. If the world has 850 entities or more, others are evicted first until
   846 are left. The incoming component is spared. When nothing more can go, the console's code goes on trying.
   With GAME_BUILD the eviction stops above 846 instead. After insertion, queue sleep only if requested and the
   body is alone in an active, non-fixed island, the group of bodies it is solved with. Then recover pending
   islands. */
void __stdcall havok_world_add_entity(void *entity, bool starts_asleep);

#endif
