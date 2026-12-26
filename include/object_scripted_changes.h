/* Scripts can attach one object to another by their markers and set velocity along an object's own axes. */

#ifndef OBJECT_SCRIPTED_CHANGES_H
#define OBJECT_SCRIPTED_CHANGES_H

#include "base_definitions.h"

union vector3f;

/* Joins the other marker to the first. Skips NONE indices, carried items and children already attached. */
void __fastcall object_attach_at_markers(
	long object_index, long marker_name, long other_object_index, long other_marker_name);

void __fastcall scripted_vector_scale(vector3f const *vector, real scale, vector3f *result);

/* Sets linear velocity in world units per second along the three local axes. Ignores NONE.
   Speeds above 0.01 wake the object and its parents. */
void __fastcall object_set_velocity_along_axes(
	long object_index, real forward_speed, real left_speed, real up_speed);

#endif
