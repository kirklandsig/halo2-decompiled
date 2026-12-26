/* The object camera: a camera that scripts place at a marker of a named scenario object. */

#ifndef OBJECT_CAMERA_H
#define OBJECT_CAMERA_H

#include "base_definitions.h"

struct transform4x3f;

/* Attaches the camera to a named scenario object. A zero field of view keeps the current angle,
   otherwise the range is 10 to 160 degrees. NONE or no loaded scenario turns the camera off. */
void __fastcall object_camera_set(long object_index, long marker_name, real field_of_view_degrees);

/* Uses the first matching marker or falls back to the first node. No fallback node turns the camera off.
   Returns whether a view was found. A non-null transform receives the view or the identity on failure. */
bool __fastcall object_camera_get_transform(transform4x3f *transform);

#endif
