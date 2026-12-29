// @flags /O2 /GL-
// This type descriptor callback copies the user value and speed settings from a description to an existing swept shape.
// The child and radius in the description are ignored.

#include "physlib_swept_shape_configure.h"
#include "physlib_swept_shape.h"

// @retail 0x2dc0d0
void __cdecl physlib_swept_shape_apply_settings(c_physlib_swept_shape *object,
	s_physlib_sweep_settings const *description)
{
	object->physlib_swept_shape_set_settings(description);
}
