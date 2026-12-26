/* The game makes room in the simulation world for a new entity and can request that the entity start
   asleep. */

#ifndef HAVOK_ENTITY_INSERTION_H
#define HAVOK_ENTITY_INSERTION_H

/* At 850 entities or more, eviction reduces the count to 846 or fewer and spares the incoming component.
   After insertion, queue sleep only if requested and the body is alone in its island. Then recover pending islands. */
void __stdcall havok_world_add_entity(void *entity, bool starts_asleep);

#endif
