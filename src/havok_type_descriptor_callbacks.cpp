// @flags /O2 /GL- /GX
// Havok treats type descriptors like other objects. Their callbacks create them from plain records
// and write their fields back to those records.
#include "havok_type_descriptor.h"
#include "havok_type_descriptor_callbacks.h"

// The declared item list and count in the output record stay untouched.
// @retail 0x2da000
void __cdecl havok_type_descriptor_get_description(c_havok_type_descriptor_values const *object, s_havok_type_description *out)
{
	object->get(out);
}

// @retail 0x2da070
c_havok_type_descriptor *__cdecl havok_type_descriptor_create(s_havok_type_descriptor_settings const &values)
{
	return new c_havok_type_descriptor(values);
}
