/* The object camera: a camera that scripts place at a marker of a named scenario object.
   A marker is a named position and orientation on one of the object's nodes. */

#ifndef OBJECT_CAMERA_H
#define OBJECT_CAMERA_H

#include "base_definitions.h"

struct transform4x3f;

/* Attaches the camera to a named scenario object. Zero keeps the current vertical field of view.
   Other angles are clamped to 10 through 160 degrees. An object index of NONE or no loaded scenario
   turns the camera off. Outside a cutscene the renderer clears the camera after each view. */
void __fastcall object_camera_set(long object_index, long marker_name, real field_of_view_degrees);

/* Finds the camera's position and axes in the world and returns true if it finds a view.
   Uses the first matching marker or falls back to the first node. No fallback node turns the camera off.
   A non-null transform receives the view or the identity on failure. */
bool __fastcall object_camera_get_transform(transform4x3f *transform);

#endif
