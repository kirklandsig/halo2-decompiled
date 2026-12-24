#ifndef LIGHT_MARKS_STORAGE_H
#define LIGHT_MARKS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the light marks of the visibility pass: a flag set while the light walk
   (visibility_gather_objects_and_lights) runs and the current stamp it gives each light it reaches.
   Retail keeps them in one block, so LTCG sees the flag's stores as reaching
   the walk's stamp reads */
struct s_light_marks_storage
{
	bool active;
	byte unknown_1[0x3];
	long stamp;
};

extern s_light_marks_storage g_light_marks_storage;
typedef char assert_light_marks_offset_0[(offsetof(s_light_marks_storage, active) == 0x0) ? 1 : -1];
typedef char assert_light_marks_offset_4[(offsetof(s_light_marks_storage, stamp) == 0x4) ? 1 : -1];

typedef char assert_light_marks_size[(sizeof(s_light_marks_storage) == 0x8) ? 1 : -1];

#endif
