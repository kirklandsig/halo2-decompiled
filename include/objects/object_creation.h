/* Creating an object gives it a header and room for its model and attachments. Its first update waits
   until tick end, when only active, awake objects without a deletion request get a deferred update. */

#ifndef OBJECT_CREATION_H
#define OBJECT_CREATION_H

/* Creates an object from a placement and returns its index, or NONE on cancellation or failure. The object can
   already be marked for deletion. creation points to an s_object_placement_data. Use object_placement_set_defaults
   in object_transforms.h to initialize it. Unless the placement skips adjustment, the object's type can change it
   or cancel it by setting tag_index to NONE. If creation proceeds, the call may fill in a missing location
   whether or not the placement skips adjustment. */
long __stdcall object_new_from_placement(void *creation);

#endif
