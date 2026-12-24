// @flags /O2 /GL-
#include "reference_base_318970.h"
// Release a contact-manager block using its recorded size and tag 0x1d.
// @retail 0x318950
void __cdecl havok_contact_manager_free(c_havok_reference_base *object)
{
	g_havok_block_allocator->release_block(object,object->memory_size,0x1d);
}
