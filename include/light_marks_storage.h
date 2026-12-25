/* Each visibility query advances the stamp and sets active while visibility_gather_objects_and_lights
   runs. Once a light enters the list, light_mark_visited gives it the current stamp so other
   clusters skip it. */

#ifndef LIGHT_MARKS_STORAGE_H
#define LIGHT_MARKS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* The active flag and stamp share one block to match the original's code. */
struct s_light_marks_storage
{
	bool active;
	byte unknown_1[0x3];
	long stamp;
};

extern s_light_marks_storage g_light_marks_storage;
CHECK_OFFSET(s_light_marks_storage, active, 0x0);
CHECK_OFFSET(s_light_marks_storage, stamp, 0x4);

CHECK_SIZE(s_light_marks_storage, 0x8);

#endif
