/* The scenario's trigger volumes: boxes placed in the world or on a node of an object. */

#ifndef TRIGGER_VOLUMES_H
#define TRIGGER_VOLUMES_H

struct transform4x3f;
union point3f;

bool __fastcall trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix);

/* Tells whether a point is inside a trigger volume; a point on a face is outside. The point is brought
   into the volume's space as matrix4x3_unapply_point does. */
bool __fastcall trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* Tells whether the center of an object is inside a trigger volume. */
bool __fastcall trigger_volume_contains_object(long object_index, long trigger_volume_index);

#endif
