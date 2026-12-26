/* Visible materials go into three queues, one for the view, one for what a light falls on and one for
   what casts a shadow in it. */

#ifndef RENDER_SOURCE_STORAGE_H
#define RENDER_SOURCE_STORAGE_H

#include "base_definitions.h"

enum e_render_queue
{
	_render_queue_view = 0,
	_render_queue_lit = 1,
	_render_queue_shadow_casters = 2,
	k_render_queue_count = 3,
	/* A selection for render_queue_add_visible_part, never an index into groups. Queues lit parts
	   as receivers only and skips parts that only cast shadows. */
	_render_queue_lit_only = 3,
};

struct s_record_source;

/* One queue of draw sources. Bit n of flags means a source in the current batch requests render mode n.
   To draw a batch separately, the renderer saves the old mask in saved_flags, clears flags and
   sets first to the index where it starts appending sources. Drawing starts at that index. */
struct s_record_sources
{
	dword capacity;
	long count;
	dword flags;
	long first;
	dword saved_flags;
	s_record_source *sources;
};

/* render_queues_initialize allocates a separate source array for each queue. */
struct s_render_source_storage
{
	s_record_sources groups[k_render_queue_count];
};

extern s_render_source_storage g_render_source_storage;

#endif
