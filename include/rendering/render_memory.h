/* All views in a frame share render memory for node matrices and lighting. draw_all_views resets the byte offset
   each frame without clearing the data. */

#ifndef RENDER_MEMORY_H
#define RENDER_MEMORY_H

#include "base_definitions.h"

#define k_render_memory_invalid_bit 0x80000000

enum
{
	k_render_memory_handle_offset_mask = 0x0fffffff,
	k_render_memory_workspace_bytes = 0x27000,
	k_render_memory_record_bytes = 0x6000,
	k_render_memory_alignment = 4,
};

/* The arena hands out offsets into data. size is the number of bytes already handed out. */
struct s_matrix_workspace
{
	long size;
	byte data[k_render_memory_workspace_bytes];
};

/* The renderer keeps the workspace and the pending cache writeback together.
   workspace.size tracks allocations. The separate unused_frame_count resets each frame.
   Only initialization clears the unused active flag, record count and records. */
struct s_render_memory_arena
{
	byte initialized;
	byte pad_01[7];
	s_matrix_workspace workspace;
	long unused_frame_count;
	byte unused_initial_active;
	byte pad_27011[3];
	long unused_initial_value_a;  /* Zeroed at initialization and never read. */
	long unused_frame_value;  /* Reset before drawing any views and never read. */
	long unused_initial_value_b;  /* Zeroed at initialization and never read. */
	union
	{
		byte frame_state_bytes[0x20];  /* The last real gets 98304.0f each frame and is never read. */
		struct
		{
			byte unknown27020[0x18];
			bool writes_back_cache;  /* If set, sorted_records_draw_begin writes back the processor's cache and clears this flag. No code here sets it. */
		};
	};
	long unused_initial_record_count;
	byte unused_initial_records[k_render_memory_record_bytes];
};

extern s_render_memory_arena g_render_memory_arena;

/* Rounds the requested byte count up to k_render_memory_alignment and reserves that much frame memory.
   Returns a handle, which is the byte offset in workspace.data. Returns NONE without advancing the offset
   if the request fails. */
static inline long render_memory_allocate(long bytes)
{
	long result = NONE;
	long whole_size = bytes;
	long remainder = bytes % k_render_memory_alignment;
	if (remainder)
		whole_size = bytes - remainder + k_render_memory_alignment;
	long size = g_render_memory_arena.workspace.size + whole_size;
	if (size <= k_render_memory_workspace_bytes)
	{
		result = g_render_memory_arena.workspace.size & k_render_memory_handle_offset_mask;
		g_render_memory_arena.workspace.size = size;
	}
	return result;
}

/* Accepts any handle other than NONE with its highest bit clear. This does not check whether the
   offset lies within the space allocated this frame. */
static inline bool render_memory_handle_valid(long handle)
{
	return handle != NONE && (handle & k_render_memory_invalid_bit) == 0;
}

#endif
