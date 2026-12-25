/* Requests deletion of flock members when leaving a structure BSP or unloading the map. */

#ifndef FLOCK_CLEANUP_H
#define FLOCK_CLEANUP_H

/* Requests the deletion of all flock members and marks the flock pool as invalid, when the map is
   unloaded. */
void __fastcall flock_invalidate_map_storage();

/* Requests the deletion of all flock members and releases the flocks, when a structure bsp is left. */
void __fastcall flock_dispose_from_old_bsp();

#endif
