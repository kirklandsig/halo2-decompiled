/* A change in overflow memory use during collision detection or an island merge marks an island for
   recovery. */

#ifndef HAVOK_ISLAND_RECOVERY_H
#define HAVOK_ISLAND_RECOVERY_H

/* Cleanup fixes the motion of client copies and requests deletion of other selected objects. It returns
   any objects set aside for reinsertion to the physics world. */
void __fastcall havok_recover_pending_islands();

#endif
