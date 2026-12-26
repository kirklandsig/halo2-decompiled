// @flags /O2 /GL-
// The type descriptor identifies the deactivator that rejects both sleep tests.

#include "havok_shared_deactivator_descriptor.h"

unsigned char g_havok_shared_deactivator_type[k_havok_type_descriptor_size];

// @retail 0x31c4a0
void *__cdecl havok_shared_deactivator_get_class()
{
	return g_havok_shared_deactivator_type;
}
