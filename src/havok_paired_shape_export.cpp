// @flags /O2 /GL- /GX

// The type descriptor calls this wrapper to export a paired shape into caller-supplied storage.
#include "havok_paired_shape_export.h"

// A paired shape stores a user value and separate references for bounds and ray tests.
// @retail 0x2fe0a0
void __cdecl havok_paired_shape_get_description(c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out)
{
	object->havok_paired_shape_export_description(out);
}
