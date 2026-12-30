/* Fixups turn offsets in a loaded geometry block into pointers and build vertex buffer headers.
   The cache checks when the graphics device has finished with the buffers. */

#ifndef GEOMETRY_FIXUPS_H
#define GEOMETRY_FIXUPS_H

#include "base_definitions.h"

/* Each 0x10-byte entry in the group's resources array links one array, data pointer or vertex stream.
   For a block in a file, the section starts eight bytes into the block. target_offset counts from
   there. Skip entries whose offset is NONE. Otherwise the first resource byte for this entry is at
   section_data_size + offset from the start of the section. */
struct s_fixup_entry
{
	byte type;  /* 0 for an array, 1 for raw data, 2 for a vertex stream. */
	byte unknown1;
	word unknown2;
	word target_offset;  /* Bytes from the start of the section. */
	union
	{
		word element_size;  /* For an array: bytes per element. */
		word target_index;  /* For a vertex stream: its index in an array, or 0xffff if it lies in the section itself. */
	};
	long resource_size;  /* Bytes. */
	long offset;  /* Bytes from the resource data, or NONE to skip this entry. */
};

/* The loader writes a count and a pointer in the tag for the section. It writes another pair
   in the section for each array and raw data entry whose offset is not NONE. */
struct s_fixup_pointer
{
	long count;  /* One for the section, elements for an array, bytes for raw data. */
	byte *pointer;
};

/* The vertex stream holds this resource header. The device uses the low 28 bits of the address. */
struct s_fixup_trailer
{
	long common;
	dword physical_address;
	long resource_lock;
};

/* A geometry stream as the loader writes it. The renderer reads the count as an unsigned word
   and the addresses as a data pointer and a buffer handle in s_geometry_stream. */
struct s_fixup_stream
{
	byte format;
	byte stride;  /* Bytes per vertex. */
	short vertex_count;
	long data_offset;  /* Bytes from data to the first vertex. */
	long offset;  /* Bytes to the first vertex in the graphics buffer. */
	long data;
	s_fixup_trailer *buffer;
	s_fixup_trailer inline_trailer;
};

/* The loader needs only the prefix of s_geometry_block_info, with a typed array of fixup entries. */
struct s_fixup_group
{
	long block_offset;
	long block_size;
	long section_data_size;  /* Section size in bytes. The resource data follows the section. */
	long resource_data_size;
	long resource_count;
	s_fixup_entry *resources;
	long owner_tag_datum_index;
	short owner_tag_section_offset;  /* Bytes from this record to the root s_fixup_pointer. */
};

/* Links the section and its resources. In all three calls base points to the eight-byte header
   immediately before the section. The loader treats every type except 0 and 1 as a vertex
   stream. Only type 2 participates in the busy and wait checks. */
void fixup_group_apply(s_fixup_group *group, byte *base);

/* True while the device still uses a vertex buffer linked by a type 2 entry. */
bool fixup_group_is_busy(s_fixup_group *group, byte *base);

/* Waits for the device to finish with each linked type 2 buffer before the cache reuses the pages. */
void fixup_group_wait_until_idle(s_fixup_group *group, byte *base);

#endif
