/* Creating an object gives it a header, room for its model and attachments, and a first update at tick end. */

#ifndef OBJECT_CREATION_H
#define OBJECT_CREATION_H

/* The type can adjust or cancel the supplied s_object_placement_data. Returns NONE on cancellation or
   failure. A successful placement returns the object index even if the object is already marked for deletion. */
long __stdcall object_new_from_placement(void *creation);

#endif
