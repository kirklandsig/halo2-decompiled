/* Scripts can attach one object to another by their markers and set velocity along an object's own axes.
   scripted_vector_scale is a general vector helper that other files use too.
   object_scale_with_children, from the same source file, is declared in hs_game_evaluators.h. */

#ifndef OBJECT_SCRIPTED_CHANGES_H
#define OBJECT_SCRIPTED_CHANGES_H

#include "base_definitions.h"

union vector3f;

/* Tries to attach other_object_index to object_index. A zero or NONE other_marker_name puts the child's
   origin at the parent marker. Skips NONE object indices and children already attached or carried.
   Any other child is deactivated and moved, even if the link is then rejected because it would make an
   object its own ancestor. */
void __fastcall object_attach_at_markers(
	long object_index, long marker_name, long other_object_index, long other_marker_name);

/* Multiplies a vector by a number. */
void __fastcall scripted_vector_scale(vector3f const *vector, real scale, vector3f *result);

/* Sets linear velocity in world units per second along the three local axes. Ignores NONE.
   A combined speed above 0.01 wakes the object and its parents and requests a post-physics update. */
void __fastcall object_set_velocity_along_axes(
	long object_index, real forward_speed, real left_speed, real up_speed);

#endif
