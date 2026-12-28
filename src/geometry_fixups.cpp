// @flags /O2 /Ob1 /Gr
/* Turns offsets in a loaded geometry cache block into pointers and builds vertex buffer
   headers for the graphics device. Each fixup entry tells the loader where to write one
   of these references. The cache also checks whether the device still uses the buffers
   and can wait for it to finish before reusing the memory. */

#include "base_definitions.h"
#include <xtl.h>
#include "geometry_fixups.h"
#include "geometry_cache.h"
#include "render_geometry.h"

enum
{
	k_fixup_inline_target_index = 0xFFFF,
	_fixup_entry_array = 0,
	_fixup_entry_data = 1,
	_fixup_entry_resource = 2  /* A vertex stream. */
};

#define k_fixup_block_header_size 8

// A vertex stream fixup writes the stream description used by the renderer and a resource header just after it.
CHECK_SIZE(s_fixup_entry, 0x10);
CHECK_SIZE(s_fixup_pointer, 8);
CHECK_SIZE(s_fixup_trailer, sizeof(D3DResource));
CHECK_SIZE(s_fixup_element, sizeof(s_geometry_stream));
CHECK_OFFSET(s_fixup_element, stride, offsetof(s_stream_description, stride));
CHECK_OFFSET(s_fixup_element, vertex_count, offsetof(s_stream_description, vertex_count));
CHECK_OFFSET(s_fixup_element, data_offset, offsetof(s_stream_description, data_offset));
CHECK_OFFSET(s_fixup_element, offset, offsetof(s_stream_description, offset));
CHECK_OFFSET(s_fixup_element, data, offsetof(s_stream_description, data));
CHECK_OFFSET(s_fixup_element, buffer, offsetof(s_stream_description, buffer));
CHECK_OFFSET(s_fixup_element, inline_trailer, sizeof(s_stream_description));
CHECK_OFFSET(s_fixup_group, section_data_size, offsetof(s_geometry_block_info, section_data_size));
CHECK_OFFSET(s_fixup_group, resource_count, offsetof(s_geometry_block_info, resource_count));
CHECK_OFFSET(s_fixup_group, resources, offsetof(s_geometry_block_info, resources));
CHECK_OFFSET(s_fixup_group, owner_tag_section_offset, offsetof(s_geometry_block_info, owner_tag_section_offset));

// Returns the vertex stream this entry targets. The stream can live directly in the
// section or in an array linked by an earlier entry.
PRIVATE inline s_fixup_element *fixup_entry_target(s_fixup_entry *entry, byte *section_data)
{
	if (entry->target_index == k_fixup_inline_target_index)
		return (s_fixup_element *)(section_data + entry->target_offset);
	return (s_fixup_element *)(((s_fixup_pointer *)(section_data + entry->target_offset))->pointer +
		entry->target_index * (long)sizeof(s_fixup_element));
}

// Link the section first, then resolve each reference into the resource data that follows it.
// Unknown entry types follow the vertex stream path but are skipped by the busy checks.
// @retail 0x223c70
void fixup_group_apply(s_fixup_group *group, byte *base)
{
	byte *section_data = base + k_fixup_block_header_size;
	s_fixup_pointer *root = (s_fixup_pointer *)((byte *)group + group->owner_tag_section_offset);
	root->count = 1;
	root->pointer = section_data;
	for (long entry_index = 0; entry_index < group->resource_count; entry_index++)
	{
		s_fixup_entry *entry = &group->resources[entry_index];
		if (entry->offset == NONE)
			continue;
		byte *address = base + group->section_data_size + entry->offset + k_fixup_block_header_size;
		switch (entry->type)
		{
		case _fixup_entry_array:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(section_data + entry->target_offset);
			// For an array, target_index holds the size of one element in bytes.
			target->count = entry->resource_size / entry->target_index;
			target->pointer = address;
			break;
		}
		case _fixup_entry_data:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(section_data + entry->target_offset);
			target->count = entry->resource_size;
			target->pointer = address;
			break;
		}
		default:
		{
			// Subtract data_offset from the first vertex address to find the start of the buffer.
			// The CPU uses the full address. The graphics device uses its low 28 bits.
			s_fixup_element *element = fixup_entry_target(entry, section_data);
			short vertex_count = (short)((entry->resource_size - element->offset) / element->stride);
			element->data = (long)address - element->data_offset;
			element->vertex_count = vertex_count;
			s_fixup_trailer *trailer = &element->inline_trailer;
			element->buffer = trailer;
			trailer->common = k_vertex_buffer_one_reference;
			trailer->physical_address = (dword)address - element->data_offset;
			trailer->resource_lock = 0;
			trailer->physical_address &= (long)k_vertex_buffer_physical_address_mask;
			break;
		}
		}
	}
}

PRIVATE inline bool fixup_element_is_busy(s_fixup_element *element)
{
	D3DResource *resource = (D3DResource *)element->buffer;
	bool busy = false;
	if (resource)
		busy = resource->IsBusy() > 0;
	return busy;
}

// Tells whether the graphics device reports any of the block's vertex buffers as busy.
// A single busy result keeps a recently used linked block in the cache. The port waits and reports false.
// @retail 0x223d80
bool fixup_group_is_busy(s_fixup_group *group, byte *base)
{
	bool result = false;
	byte *section_data = base + k_fixup_block_header_size;
	for (long entry_index = 0; entry_index < group->resource_count; entry_index++)
	{
		s_fixup_entry *entry = &group->resources[entry_index];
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

// Wait for the graphics device before the allocator reuses these pages.
// @retail 0x223e00
void fixup_group_wait_until_idle(s_fixup_group *group, byte *base)
{
	byte *section_data = base + k_fixup_block_header_size;
	for (long entry_index = 0; entry_index < group->resource_count; entry_index++)
	{
		s_fixup_entry *entry = &group->resources[entry_index];
		if (entry->offset != NONE && entry->type == _fixup_entry_resource)
		{
			D3DResource *resource = (D3DResource *)fixup_entry_target(entry, section_data)->buffer;
			if (resource)
				resource->BlockUntilNotBusy();
		}
	}
}
