/* The scripted camera can move between points, play an animation or look through a unit's eyes. */

#ifndef CAMERA_SCRIPTING_VIEW_H
#define CAMERA_SCRIPTING_VIEW_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* s_camera_scripting_object_view::mode. The last one looks through the eyes of a unit, object_index. */
enum
{
	_camera_scripting_mode_none = 0,
	_camera_scripting_mode_point,
	_camera_scripting_mode_pan,
	_camera_scripting_mode_animation,
	_camera_scripting_mode_first_person
};

/* The first 0x40 bytes of s_camera_scripting_storage in camera_lifecycle.h.
   The point, pan or animation settings follow object_index. */
struct s_camera_scripting_object_view
{
	bool is_enabled;
	bool has_new_command; /* set until the director takes the command */
	short mode;
	real field_of_view_time; /* elapsed seconds */
	real field_of_view_duration; /* seconds */
	real field_of_view_start; /* radians */
	real field_of_view_target; /* Radians. Only a playing cutscene uses a nonzero override. */
	long ticks; /* time left in a point transition or animation */
	point3f position;
	vector3f forward;
	vector3f up;
	long object_index; /* Reference object for a point, animation clock unit, first-person unit or NONE. */
};
CHECK_OFFSET(s_camera_scripting_object_view, field_of_view_time, 0x4);
CHECK_OFFSET(s_camera_scripting_object_view, ticks, 0x14);
CHECK_OFFSET(s_camera_scripting_object_view, object_index, 0x3c);

/* Returns the unit only for an enabled first-person camera with a valid unit. Otherwise returns NONE. */
long __fastcall camera_scripting_get_first_person_unit(void);

/* Copies the matrix of an object's first node, or the identity if there is no such object. */
void __fastcall object_get_root_matrix(long object_index, transform4x3f *matrix);

#endif
