// @flags /O2 /GL-
// This callback sets a type description to its defaults, which are all zero. A type description is the record of eight
// fields that a type descriptor is created from. If the caller then exports a descriptor into this record, the declared
// item list and count stay zero because the export skips them.

#include "physlib_type_description_clear.h"
#include "physlib_type_descriptor_callbacks.h"

// Sets all eight fields of the type description to zero. A null pointer has no effect.
// @retail 0x2da010
void __cdecl physlib_type_description_construct(s_physlib_type_description *description)
{
	if (description)
	{
		description->type_name = 0;
		description->callbacks = 0;
		description->parent_type = 0;
		description->description_size = 0;
		description->declared_items = 0;
		description->declared_item_count = 0;
		description->members = 0;
		description->member_count = 0;
	}
}
