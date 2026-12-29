/* Requesting deletion marks an object without freeing it. objects_finish_tick normally frees marked
   objects, but map changes and garbage collection can free them immediately. */

#ifndef OBJECT_DELETION_H
#define OBJECT_DELETION_H

/* Marks the object for deletion, which hides it and its descendants. First unlinks its attached lights if it
   is visible and its root is in the map's clusters (spatial regions joined by portals). Then releases its name,
   placement identity, map item (the multiplayer placement that spawned it), network entity and the values that
   scripts blend over time. Also removes it from the garbage list and from the carrier list, which holds objects
   that carry riders, such as moving platforms. */
void __stdcall object_request_deletion(long object_index);

#endif
