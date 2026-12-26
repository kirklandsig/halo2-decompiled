/* Requesting deletion marks an object without freeing it. objects_finish_tick normally frees marked
   objects, but map changes and garbage collection can free them immediately. */

#ifndef OBJECT_DELETION_H
#define OBJECT_DELETION_H

/* Unlinks attached lights if the object is visible and its root is in the clusters. Marks the object
   for deletion, which hides it and its descendants. Releases its name, placement identity, map item,
   network entity and blended values and removes it from the carrier and garbage lists. */
void __stdcall object_request_deletion(long object_index);

#endif
