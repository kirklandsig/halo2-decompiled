/* Island recovery frees physics memory by fixing objects or requesting their deletion on marked islands.
   An island groups bodies that the solver processes together. Overflow memory is the extra memory
   that physics borrows when its main pool runs short. A change in its use during collision detection
   or an island merge marks an island for recovery. */

#ifndef PHYSLIB_ISLAND_RECOVERY_H
#define PHYSLIB_ISLAND_RECOVERY_H

/* Skip cleanup if no recovery is pending or cleanup is already running.
   On marked islands, consider only objects with nonfixed bodies. On a network client, give selected
   objects linked to simulation entities fixed motion. Request deletion of the other selected objects.
   If other objects qualify on an island, take bipeds and machines out of the physics world
   and put them back in instead. */
void __fastcall physlib_recover_pending_islands();

#endif
