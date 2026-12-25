/* Changes that scripts make to objects: attaching an object to another's marker, scaling an object and its
   children over time, and setting an object's velocity along its own axes. */

#ifndef OBJECT_SCRIPTED_CHANGES_H
#define OBJECT_SCRIPTED_CHANGES_H

#include "base_definitions.h"

union vector3f;

/* Attaches other_object_index to a marker of object_index. It does nothing if the other object has a
   parent already, or is a weapon, equipment or garbage (types 2 to 4) with bit 0 of its item flags set. */
void __fastcall object_attach_at_markers(
	long object_index, long marker_name, long other_object_index, long other_marker_name);

void __fastcall scripted_vector_scale(vector3f const *vector, real scale, vector3f *result);

/* Sets an object's linear velocity from speeds along its forward, left and up axes. */
void __fastcall object_set_velocity_along_axes(
	long object_index, real forward_speed, real left_speed, real up_speed);

#endif
