/* The renderer and the HUD use the camera position and viewport to project points and spheres onto the screen. */

#ifndef RENDER_VIEW_RECORDS_H
#define RENDER_VIEW_RECORDS_H

#include "camera_storage.h"
#include "projection_storage.h"
#include "object_shadow_markers.h"

/* The start of the current view's s_camera_storage. Bounds are in pixels.
   The s_view in src/frustum_projection.cpp describes a different camera, s_planar_camera. */
struct s_view
{
	point3f position;
	byte orientation_and_field_of_view[offsetof(s_camera_storage, top) - sizeof(point3f)];
	short_rectangle2d bounds;
};
CHECK_OFFSET(s_view, bounds, 0x30);

#endif
