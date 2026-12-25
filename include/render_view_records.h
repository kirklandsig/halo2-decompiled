/* The parts of a view and of an object that the functions of render_light_setup.cpp read to place points
   and bounding spheres on the screen, together with the camera, the projection and the marked objects they
   use. */

#ifndef RENDER_VIEW_RECORDS_H
#define RENDER_VIEW_RECORDS_H

#include "camera_storage.h"

/* The camera of a view, as s_camera_storage has it: where it is and which part of the screen it fills. */
struct s_view
{
	point3f position;
	byte unknown0c[0x24];
	short_rectangle2d bounds;
};

#include "projection_storage.h"

/* An object, with the center and the radius of its bounding sphere. The radius is a real, though declared
   long. */
struct s_obj
{
	byte unknown00[0x30];
	point3f position;
	long bounds_radius;
};

/* Each object header ends with an object pointer at byte 8. The array starts there and advances
   12 bytes per header, so the two words after each pointer belong to the next header. */
struct s_obj_element
{
	s_obj *obj;
	long unknown04;
	long unknown08;
};

struct s_obj_array
{
	byte unknown00[8];
	s_obj_element elements[1];
};

#include "object_shadow_markers.h"

#endif
