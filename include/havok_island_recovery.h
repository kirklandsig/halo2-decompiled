/* A change in overflow memory use during collision detection or an island merge marks an island for
   recovery. */

#ifndef HAVOK_ISLAND_RECOVERY_H
#define HAVOK_ISLAND_RECOVERY_H

/* Skip cleanup if no recovery is pending or cleanup is already running. Give selected client copies fixed
   motion and request deletion of other selected objects. Reinsert deferred bodies into the world. */
void __fastcall havok_recover_pending_islands();

#endif
