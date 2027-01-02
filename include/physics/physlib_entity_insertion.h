/* The game tries to make room for a new entity and can ask that it start asleep. */

#ifndef PHYSLIB_ENTITY_INSERTION_H
#define PHYSLIB_ENTITY_INSERTION_H

/* Adds an entity to the physics world. When the game counts 850 or more entities, it tries to evict
   objects until it counts 846 or fewer. It spares the entity's physics component. When nothing more can go,
   the console's code keeps trying. In the PC version the game can stop above 846 instead. After insertion,
   it queues sleep only if requested and the body is alone in an active, non-fixed island, the group of
   bodies it is solved with. It then checks islands marked for recovery after a change in overflow
   memory use. Recovery can give selected client copies fixed motion or request deletion of other
   objects. Client copies are a client's copies of objects that the host controls. */
void __stdcall physlib_world_add_entity(void *entity, bool starts_asleep);

#endif
