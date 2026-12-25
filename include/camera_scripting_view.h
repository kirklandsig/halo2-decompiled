/* The scripted camera can look through a unit's eyes and change its field of view over time. */

#ifndef CAMERA_SCRIPTING_VIEW_H
#define CAMERA_SCRIPTING_VIEW_H

#include "base_definitions.h"

/* the start of the scripted camera's state (g_camera_scripting_globals) */
struct s_camera_scripting_object_view
{
	bool is_enabled;
	bool has_new_command;
	short mode;
	byte unknown04[0x3c - 0x4];
	long object_index;
};

/* s_camera_scripting_object_view::mode. The last one looks through the eyes of a unit, object_index. */
enum
{
	_camera_scripting_mode_none = 0,
	_camera_scripting_mode_point,
	_camera_scripting_mode_pan,
	_camera_scripting_mode_animation,
	_camera_scripting_mode_first_person
};

struct transform4x3f;

/* Returns the unit through whose eyes the scripted camera looks, or NONE. */
long __fastcall camera_scripting_get_first_person_unit(void);

/* Copies the matrix of an object's first node, or the identity if there is no such object. */
void __fastcall object_get_root_matrix(long object_index, transform4x3f *matrix);

#endif
