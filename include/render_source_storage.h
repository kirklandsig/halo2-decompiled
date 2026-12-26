#ifndef RENDER_SOURCE_STORAGE_H
#define RENDER_SOURCE_STORAGE_H

/* The three render queues that render_queue.cpp fills with the visible materials and the passes draw from:
   one for the view, one for what a light falls on and one for what casts a shadow in it. */

#include "base_definitions.h"

struct s_record_source;

/* Bit n of flags means at least one source in the current batch requests render mode n.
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

enum e_render_queue
{
	_render_queue_view = 0,
	_render_queue_lit = 1,
	_render_queue_shadow_casters = 2,
	k_render_queue_count = 3,
	/* For render_queue_add_visible_part: what the light falls on, without queueing it as a caster too */
	_render_queue_lit_only = 3,
};

struct s_render_source_storage
{
	s_record_sources groups[k_render_queue_count];
};

extern s_render_source_storage g_render_source_storage;

#endif
