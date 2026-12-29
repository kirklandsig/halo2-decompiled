// @flags /O2 /GL- /GX
// The physics library treats type descriptors like other objects. Their callbacks create them from
// plain records and write their fields back to those records.
#include "physlib_type_descriptor.h"
#include "physlib_type_descriptor_callbacks.h"

// Copies six fields from the descriptor into the output record.
// The declared item list and count keep their previous values.
// @retail 0x2da000
void __cdecl physlib_type_descriptor_get_description(c_physlib_type_descriptor_values const *object, s_physlib_type_description *out)
{
	object->get(out);
}

// Builds a descriptor from all eight fields and shares the record's item and member lists.
// The record has the same layout as s_physlib_type_description, which the export fills.
// @retail 0x2da070
c_physlib_type_descriptor *__cdecl physlib_type_descriptor_create(s_physlib_type_descriptor_settings const &values)
{
	return new c_physlib_type_descriptor(values);
}
