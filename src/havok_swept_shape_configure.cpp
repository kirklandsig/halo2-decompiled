// @flags /O2 /GL-
// The type descriptor updates the user value and speed settings of an existing swept shape.
// The child and radius in the description are ignored.

#include "havok_swept_shape_configure.h"
#include "havok_swept_shape.h"

// @retail 0x2dc0d0
void __cdecl havok_swept_shape_apply_settings(c_havok_swept_shape *object, s_havok_sweep_settings const *description)
{
	object->havok_swept_shape_set_settings(description);
}
