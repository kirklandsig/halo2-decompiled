/* The scripted camera can look through a unit's eyes and change its field of view over time. */

#ifndef CAMERA_SCRIPTING_VIEW_H
#define CAMERA_SCRIPTING_VIEW_H

struct s_record_pool;
struct transform4x3f;

/* Returns the index of the last element in use of a data array, or NONE if it is empty. */
long __fastcall data_last_index(s_record_pool *data);

/* Returns the unit through whose eyes the scripted camera looks, or NONE. */
long __fastcall camera_scripting_get_first_person_unit(void);

/* Copies the matrix of an object's first node, or the identity if there is no such object. */
void __fastcall object_get_root_matrix(long object_index, transform4x3f *matrix);

#endif
