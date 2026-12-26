/* The object camera: a camera that scripts place at a marker of a named scenario object. */

#ifndef OBJECT_CAMERA_H
#define OBJECT_CAMERA_H

#include "base_definitions.h"

struct transform4x3f;

/* Attaches the camera to a marker. A nonzero field of view is limited to 10 through 160 degrees.
   Zero keeps the view's current field of view. Passing NONE turns the camera off. */
void __fastcall object_camera_set(long object_index, long marker_name, real field_of_view_degrees);

/* Uses the first matching marker, falling back to the first node if the marker is absent or unnamed. If
   that fallback has no nodes, the camera turns off. Any failure returns false and the identity matrix. */
bool __fastcall object_camera_get_transform(transform4x3f *transform);

#endif
