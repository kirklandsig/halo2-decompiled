/* A stopwatch on the processor's time stamp counter, the color of the S3TC texture decoder, and the fixups
   that turn the offsets in a block of geometry into pointers once the block is in memory. */

#ifndef TIMING_COUNTERS_AND_FIXUPS_H
#define TIMING_COUNTERS_AND_FIXUPS_H

/* total holds the ticks of the finished runs; the present run counts from start unless stopped is set. */
struct timing_counter
{
	__int64 total;
	__int64 start;
	bool stopped;
};

struct S3TC_COLOR
{
	byte b, g, r, a;
};

/* One resource of a block and the place that refers to it. offset is where the resource lies in the block's
   resource data, or NONE for an entry to skip. target_offset counts from the end of the eight-byte header.
   Types 0 and 1 target an s_fixup_pointer. Type 0 sets count to value divided by target_index.
   Type 1 uses value directly. For type 2, target_index 0xFFFF selects the s_fixup_element at target_offset.
   Otherwise target_index selects an element in the array whose pointer lies four bytes past target_offset. */
struct s_fixup_entry
{
	byte type;
	byte unknown1;
	word unknown2;
	word target_offset;
	word target_index;
	long value;
	long offset;
};

struct s_fixup_pointer
{
	long count;
	byte *pointer;
};

/* The header by which the graphics device knows the data of an element. packed holds the low 28 bits of
   the resource address minus first_vertex_offset. */
struct s_fixup_trailer
{
	long count;
	dword packed;
	long resource_lock;
};

struct s_fixup_element
{
	byte unknown0;
	byte divisor;
	short quotient;
	long first_vertex_offset;
	long base;
	long relative;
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
bool fixup_group_has_resource(s_fixup_group *group, byte *base);
void fixup_group_release_resources(s_fixup_group *group, byte *base);

#endif
