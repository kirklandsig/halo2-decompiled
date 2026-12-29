/* When leaving a map or a section of the level (a structure BSP), the AI detaches flock members
   before requesting their deletion. */

#ifndef FLOCK_CLEANUP_H
#define FLOCK_CLEANUP_H

/* Requests deletion of members while the AI is active. Always marks the map's flock pool invalid. */
void __fastcall flock_invalidate_map_storage();

/* Releases every flock in the pool and requests deletion of its members. Does nothing while the AI is inactive. */
void __fastcall flock_dispose_from_old_bsp();

#endif
