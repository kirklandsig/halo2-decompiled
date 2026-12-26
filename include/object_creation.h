/* Creating an object gives it a header and room for its model and attachments. Its first update waits
   until tick end, when only active, awake objects without a deletion request get a deferred update. */

#ifndef OBJECT_CREATION_H
#define OBJECT_CREATION_H

/* Creates an object from a placement and returns its index, or NONE on cancellation or failure. The object can
   already be marked for deletion. creation points to s_object_placement_data, which the call may change: unless
   the placement skips adjustment, the object's type can alter it or cancel it by setting tag_index to NONE, and
   a missing location may be filled in. */
long __stdcall object_new_from_placement(void *creation);

#endif
