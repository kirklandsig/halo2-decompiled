#ifndef RENDER_TARGETS_H
#define RENDER_TARGETS_H

#include "base_definitions.h"

/* An entry of the table. allocation_kind is 1 for a target with memory of its own, 2 for one inside the
   memory of another target and 3 for one in memory borrowed from the texture cache. sub_header is the
   texture header and elements holds a surface header for each level. allocation_offset counts how much of
   the entry's memory allocate_entry_bytes has handed out. A target that is pending release has its memory
   until the graphics chip is done with it. */
struct s_render_target
{
	byte allocation_kind[4];
	long sub_header[5];
	long elements[4][6];
	long element_count;
	byte level_byte_count[4];
	long width;
	long height;
	void *data;
	byte allocation_offset[8];
	bool is_linear;
	byte is_pending_release;
	byte unknown96[2];
};

extern s_render_target g_render_targets[39];

/* Updates the dimensions. Only linear targets store packed dimensions and pitch in the texture and first
   surface headers. Other targets get zero in both fields. */
void __fastcall render_target_set_size(long index, dword width, dword height);

#endif
