// @flags /O2 /Ob1 /Gr
/* Resolves pointer and graphics resource fixups inside a loaded geometry cache block, and checks
   whether the graphics device is still using any of its resources. */

#include "base_definitions.h"
#include <xtl.h>
#include "geometry_fixups.h"

enum
{
	k_fixup_inline_target_index = 0xFFFF,
	_fixup_entry_array = 0,
	_fixup_entry_data = 1,
	_fixup_entry_resource = 2
};

#define k_fixup_block_header_size 8
#define k_fixup_element_size_shift 5
#define k_fixup_resource_address_mask 0xFFFFFFF

// Finds the resource element an entry refers to. section_data is the start of the block's data.
PRIVATE inline s_fixup_element *fixup_entry_target(s_fixup_entry *entry, byte *section_data)
{
	if (entry->target_index == k_fixup_inline_target_index)
		return (s_fixup_element *)(section_data + entry->target_offset);
	return (s_fixup_element *)(((s_fixup_pointer *)(section_data + entry->target_offset))->pointer + (entry->target_index << k_fixup_element_size_shift));
}

// Links the group to the data after the eight-byte header at base and resolves resource offsets.
// Array and data entries set counts and pointers. All other types build the same inline resource header as type 2.
// @retail 0x223c70
void fixup_group_apply(s_fixup_group *group, byte *base)
{
	byte *section_data = base + k_fixup_block_header_size;
	s_fixup_pointer *root = (s_fixup_pointer *)((byte *)group + group->pointer_offset);
	root->count = 1;
	root->pointer = section_data;
	for (long entry_index = 0; entry_index < group->entry_count; entry_index++)
	{
		s_fixup_entry *entry = &group->entries[entry_index];
		if (entry->offset == NONE)
			continue;
		byte *address = base + group->data_offset + entry->offset + k_fixup_block_header_size;
		switch (entry->type)
		{
		case _fixup_entry_array:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(section_data + entry->target_offset);
			target->count = entry->value / entry->target_index;
			target->pointer = address;
			break;
		}
		case _fixup_entry_data:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(section_data + entry->target_offset);
			target->count = entry->value;
			target->pointer = address;
			break;
		}
		default:
		{
			s_fixup_element *element = fixup_entry_target(entry, section_data);
			short quotient = (short)((entry->value - element->base) / element->divisor);
			element->relative = (long)address - element->first_vertex_offset;
			element->quotient = quotient;
			s_fixup_trailer *trailer = &element->inline_trailer;
			element->trailer = trailer;
			trailer->count = 1;
			trailer->packed = (dword)address - element->first_vertex_offset;
			trailer->resource_lock = 0;
			trailer->packed &= k_fixup_resource_address_mask;
			break;
		}
		}
	}
}

// Tells whether the graphics device still uses the data of an element.
PRIVATE inline bool fixup_element_is_busy(s_fixup_element *element)
{
	D3DResource *resource = (D3DResource *)element->trailer;
	bool busy = false;
	if (resource)
		busy = resource->IsBusy() > 0;
	return busy;
}

// Tells whether the graphics device still uses any type 2 (_fixup_entry_resource) resource of a block.
// @retail 0x223d80
bool fixup_group_is_busy(s_fixup_group *group, byte *base)
{
	bool result = false;
	byte *section_data = base + k_fixup_block_header_size;
	for (long entry_index = 0; entry_index < group->entry_count; entry_index++)
	{
		s_fixup_entry *entry = &group->entries[entry_index];
		if (entry->offset != NONE && entry->type == _fixup_entry_resource)
		{
			if (fixup_element_is_busy(fixup_entry_target(entry, section_data)))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

// Waits until the graphics device has finished with every type 2 (_fixup_entry_resource) resource of a block.
// @retail 0x223e00
void fixup_group_wait_until_idle(s_fixup_group *group, byte *base)
{
	byte *section_data = base + k_fixup_block_header_size;
	for (long entry_index = 0; entry_index < group->entry_count; entry_index++)
	{
		s_fixup_entry *entry = &group->entries[entry_index];
		if (entry->offset != NONE && entry->type == _fixup_entry_resource)
		{
			D3DResource *resource = (D3DResource *)fixup_entry_target(entry, section_data)->trailer;
			if (resource)
				resource->BlockUntilNotBusy();
		}
	}
}
