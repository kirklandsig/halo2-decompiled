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
   resource data, or NONE for an entry to skip. target_offset is the place in the block.
   type 0: the place is an s_fixup_pointer; its count becomes value divided by target_index
   type 1: the same, but the count becomes value
   type 2: the place is an s_fixup_element, or a pointer to an array of them that target_index indexes;
           a target_index of 0xFFFF means the element itself */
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

/* The header by which the graphics device knows the data of an element. packed is its address without the
   top four bits. */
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
   data_offset is the size of the section data, behind which the resource data lies. pointer_offset is where
   this structure keeps the pointer to the loaded block. */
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
