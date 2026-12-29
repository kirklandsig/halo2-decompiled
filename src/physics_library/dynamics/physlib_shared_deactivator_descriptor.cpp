// @flags /O2 /GL-
// The type descriptor identifies the deactivator that rejects both sleep tests.

#include "physlib_shared_deactivator_descriptor.h"

unsigned char g_physlib_shared_deactivator_type[k_physlib_type_descriptor_size];

// @retail 0x31c4a0
void *__cdecl physlib_shared_deactivator_get_class()
{
	return g_physlib_shared_deactivator_type;
}
