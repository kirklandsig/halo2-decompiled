/* Objects marked for deletion remain allocated until the end of the tick. */

#ifndef OBJECT_DELETION_H
#define OBJECT_DELETION_H

/* Makes the object count as hidden and releases its name, placement identity, map item, network entity
   and blended values. Removes it from the carrier and garbage lists. */
void __stdcall object_request_deletion(long object_index);

#endif
