/* The scenario places box-shaped trigger volumes in the world or on an object's node. */

#ifndef TRIGGER_VOLUMES_H
#define TRIGGER_VOLUMES_H

struct transform4x3f;
union point3f;

/* Writes the volume-to-world transform. Leaves it untouched and returns false if the named object
   or its attachment node is missing. */
bool __fastcall trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix);

/* Test a world point strictly inside the box. A point on a face, a missing transform or zero scale fails. */
bool __fastcall trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* Test the center of the object's bounds. An object_index of NONE is always outside.
   trigger_volume_index must name a volume in the loaded scenario. */
bool __fastcall trigger_volume_contains_object(long object_index, long trigger_volume_index);

#endif
