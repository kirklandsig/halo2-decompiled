/* The object camera: a camera that scripts place at a marker of a named scenario object. */

#ifndef OBJECT_CAMERA_H
#define OBJECT_CAMERA_H

#include "base_definitions.h"

struct transform4x3f;

/* Attaches the object camera to a marker. The seconds parameter sets the field of view in degrees from 10
   to 160. Zero leaves it unchanged. Passing NONE for the object turns the camera off. */
void __fastcall object_camera_set(long object_index, long string_handle, real seconds);

/* Uses the first matching marker, falling back to the first node if the marker is absent or unnamed. If
   that fallback has no nodes, the camera turns off. Any failure returns false and the identity matrix. */
bool __fastcall object_camera_get_transform(transform4x3f *out);

#endif
