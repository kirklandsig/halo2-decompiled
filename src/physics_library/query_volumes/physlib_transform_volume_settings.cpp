// @flags /O2 /GL- /GX
// The default settings for a transform query volume inherit the identity transform
// from the placed shape description.
#include <new>
#include "placed_query_shape.h"
#include "physlib_transform_volume_settings.h"

// @retail 0x30b6a0
c_contact_query_transform_info::c_contact_query_transform_info()
{
}

// Initializes default volume settings in storage supplied by the caller. The type descriptor calls this.
// @retail 0x30b6b0
void __cdecl physlib_transform_volume_info_construct(void *memory)
{
	new (memory) c_contact_query_transform_info;
}
