/* Creating an object gives it a header and room for its model and attachments. Its first update waits
   until tick end, when only active, awake objects without a deletion request get a deferred update. */

#ifndef OBJECT_CREATION_H
#define OBJECT_CREATION_H

/* creation points to writable s_object_placement_data. Unless the placement skips adjustment, the type
   can change it or cancel it by setting tag_index to NONE. Placement may fill in a missing location.
   Returns NONE on cancellation or failure, otherwise the object index even if already marked for deletion. */
long __stdcall object_new_from_placement(void *creation);

#endif
