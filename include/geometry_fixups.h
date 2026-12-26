#ifndef GEOMETRY_FIXUPS_H
#define GEOMETRY_FIXUPS_H

#include "base_definitions.h"

// target_offset starts at the section data. For arrays, target_index gives the element size.
// For vertex streams it selects a stream in the array, or 0xFFFF for an inline stream.
struct s_fixup_entry
{
	byte type;
	byte unknown1;
	word unknown2;
	word target_offset;
	word target_index;
	long resource_size;
	long offset;  // Relative to the resource data, or NONE to skip this entry.
};

struct s_fixup_pointer
{
	long count;
	byte *pointer;
};

// The graphics device uses the low 28 bits of the buffer address.
struct s_fixup_trailer
{
	long common;
	dword physical_address;
	long resource_lock;
};

// The loader writes the vertex count as a signed short and the data address as a long.
struct s_fixup_element
{
	byte format;
	byte stride;
	short vertex_count;
	long data_offset;
	long buffer_offset;
	long data_address;
	s_fixup_trailer *trailer;
	s_fixup_trailer inline_trailer;
};

/* The description of a block. It is the same memory as s_geometry_block_info (geometry_cache.h):
   data_offset is the size of the section data, behind which the resource data lies. pointer_offset locates
   the root s_fixup_pointer relative to the start of this structure. */
struct s_fixup_group
{
	byte unknown0[8];
	long data_offset;
	byte unknownc[4];
	long entry_count;
	s_fixup_entry *entries;
	byte unknown18[4];
	short pointer_offset;
};

void fixup_group_apply(s_fixup_group *group, byte *base);
bool fixup_group_is_busy(s_fixup_group *group, byte *base);
void fixup_group_wait_until_idle(s_fixup_group *group, byte *base);

#endif
