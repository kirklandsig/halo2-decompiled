/* The scripted camera can move between points, play an animation or look through a unit's eyes.
   This file also declares the lookup of an object's root matrix, for cameras that follow the object. */

#ifndef CAMERA_SCRIPTING_VIEW_H
#define CAMERA_SCRIPTING_VIEW_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* s_camera_scripting_storage::mode. The last one looks through the eyes of a unit, object_index. */
enum
{
	_camera_scripting_mode_none = 0,
	_camera_scripting_mode_point,
	_camera_scripting_mode_pan,
	_camera_scripting_mode_animation,
	_camera_scripting_mode_first_person
};

/* Returns the unit only for an enabled first-person camera with a valid unit. Otherwise returns NONE. */
long __fastcall camera_scripting_get_first_person_unit(void);

/* Copies the matrix of an object's first node, or the identity if there is no such object. */
void __fastcall object_get_root_matrix(long object_index, transform4x3f *matrix);

#endif
