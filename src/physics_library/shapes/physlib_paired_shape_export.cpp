// @flags /O2 /GL- /GX

// The type descriptor calls this wrapper to export a paired shape into caller-supplied storage.
#include "physlib_paired_shape_export.h"

// Copies the user value and the pointers to the bounds shape and the child shape into the description.
// The copy leaves both reference counts unchanged.
// @retail 0x2fe0a0
void __cdecl physlib_paired_shape_get_description(
	c_physlib_paired_shape_source const *object, s_physlib_paired_shape_description *out)
{
	object->physlib_paired_shape_export_description(out);
}
