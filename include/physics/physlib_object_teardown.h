/* Detaching the physics components of game objects, before a save or a load and before the physics world
   goes away. */

#ifndef PHYSLIB_OBJECT_TEARDOWN_H
#define PHYSLIB_OBJECT_TEARDOWN_H

/* Detaches physics components from game objects and updates the count of attached objects.
   It drains queued references, discards pending merges and makes up to three passes over the objects
   while components remain. The world takes one last 10 ms step even if the pool still has entries. */
void __fastcall physlib_objects_detach_all();

#endif
