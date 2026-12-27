/* A change in overflow memory use during collision detection or an island merge marks an island for
   recovery. */

#ifndef HAVOK_ISLAND_RECOVERY_H
#define HAVOK_ISLAND_RECOVERY_H

/* Clean up marked islands by giving selected client copies fixed motion and requesting deletion
   of the other selected objects. Skip cleanup if no recovery is pending or cleanup is already running.
   Consider only nonfixed bodies. Defer bipeds and machines for reinsertion unless no other objects
   qualify on that island. */
void __fastcall havok_recover_pending_islands();

#endif
