/* The renderer keeps the vertex program, stream layouts and buffers between draws.
   Change flags tell it what to send to the graphics device. A layout change makes
   the renderer rebuild the vertex inputs. This can clear the layout change flag
   before the renderer tests whether to select the program again. */

#ifndef SHADER_CACHE_H
#define SHADER_CACHE_H

#include "base_definitions.h"
#include "shader_cache_block.h"
#include "render_device.h"

enum
{
	k_vertex_shader_binding_count = 8,
	k_vertex_stream_count = 16,
	k_vertex_attribute_format_bytes = 0x100, /* Sixteen input descriptions for the device. */
};

/* One vertex program slot in the renderer's cache. Loading a program selects slot zero. */
struct s_shader_binding
{
	/* The game reads only the tag and program index. */
	long unused_load_word; /* Zero on load. */
	long tag; /* NONE selects the built-in program table. */
	long index; /* Entry in the tag or built-in table, NONE for an empty slot. */
	long unused_slot_state; /* Zero on load, NONE on release. */
};
CHECK_SIZE(s_shader_binding, 0x10);

/* One vertex buffer supplied to the graphics device for the next draw. */
struct s_shader_stream
{
	long vertex_source; /* Address of the vertex buffer's device resource header. */
	long stride; /* Bytes between vertices. */
	long offset; /* Bytes to the first vertex. */
};
CHECK_SIZE(s_shader_stream, 0xc);

/* g_shader_cache.binding_cache holds this cache. A layout, also called a descriptor, is a row of
   g_vertex_stream_descriptor_table. vertex_shader_build_inputs builds the device attributes from the
   layouts in wanted and moves those layouts to current. It clears descriptors_changed, the layout change
   flag, each time it processes a non-NULL layout. With no such layout it leaves the flag alone. */
struct s_shader_cache
{
	s_shader_binding bindings[k_vertex_shader_binding_count];
	long active; /* Binding index, NONE before the first load. */
	long program_start; /* First instruction on the device. */
	bool program_changed;
	byte pad_89[3];
	byte const *wanted[k_vertex_stream_count]; /* Requested layout, cleared when the rebuild processes this stream. */
	byte const *current[k_vertex_stream_count]; /* The layout last applied to each stream. */
	byte vertex_attributes[k_vertex_attribute_format_bytes]; /* The vertex inputs built from the layouts. */
	bool descriptors_changed;
	byte pad_20d[3];
	s_shader_stream streams[k_vertex_stream_count];
	long stream_count; /* Applying the streams resets the count for the next draw. */
	bool streams_changed;
	byte pad_2d5[3];

	s_shader_cache();
};
CHECK_SIZE(s_shader_cache, 0x2d8);
CHECK_OFFSET(s_shader_cache, wanted, 0x8c);
CHECK_OFFSET(s_shader_cache, current, 0xcc);
CHECK_OFFSET(s_shader_cache, streams, 0x210);

/* Clears the previous streams and applies one layout without a vertex buffer, for draws that send vertices
   one by one. Select a vertex program first. layout indexes g_vertex_stream_descriptor_table from 0 to
   k_vertex_layout_count - 1. */
PRIVATE __forceinline void select_immediate_descriptor(long layout)
{
	byte const *descriptor = g_vertex_stream_descriptor_table[layout];
	vertex_streams_reset(g_shader_cache.binding_cache);
	s_shader_cache *state = (s_shader_cache *)g_shader_cache.binding_cache;
	state->wanted[0] = descriptor;
	if (state->current[0] != descriptor)
		state->descriptors_changed = true;
	vertex_shader_apply(g_shader_cache.binding_cache);
}

#endif
