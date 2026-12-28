/* Island recovery frees physics memory by fixing or deleting objects on marked islands.
   An island groups bodies that the solver processes together. Overflow memory is the extra memory
   that physics borrows when its main pool runs short. A change in its use during collision detection
   or an island merge marks an island for recovery. */

#ifndef HAVOK_ISLAND_RECOVERY_H
#define HAVOK_ISLAND_RECOVERY_H

/* Clean up marked islands by giving selected client copies fixed motion and requesting deletion
   of the other selected objects. Skip cleanup if no recovery is pending or cleanup is already running.
   Consider only nonfixed bodies. Defer bipeds and machines for reinsertion unless no other objects
   qualify on that island. */
void __fastcall havok_recover_pending_islands();

#endif
