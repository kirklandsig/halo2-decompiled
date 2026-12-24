// The vertex shader cache tracks the program, stream layouts and buffers for each draw.
// The graphics device only needs the parts that have changed since the last draw.

#ifndef SHADER_CACHE_H
#define SHADER_CACHE_H
#include "base_definitions.h"
#include "shader_storage.h"

struct s_shader_binding
{
	long field_00;
	long tag;
	long index;
	long field_0c;
};

struct s_shader_stream
{
	long vertex_source;
	long stride;
	long offset;
};

struct s_shader_cache
{
	s_shader_binding bindings[8];
	long active;
	long program_start;
	bool program_changed;
	byte field_89[3];
	byte const *wanted[16];
	byte const *current[16];
	byte vertex_attributes[0x100];
	bool descriptors_changed;
	byte field_20d[3];
	s_shader_stream streams[16];
	long stream_count;
	bool streams_changed;
	byte field_2d5[3];

	s_shader_cache();
};

extern byte const g_vertex_stream_descriptor_table[63][21];
void vertex_streams_reset(void *memory);
void __stdcall vertex_shader_apply(void *memory);

// Immediate draws use the first stream's layout without binding a vertex buffer.
// Resetting the streams also clears the layouts from the previous draw.
PRIVATE __forceinline void select_immediate_descriptor(long format)
{
	byte const *descriptor = g_vertex_stream_descriptor_table[format];
	vertex_streams_reset(g_shader_storage.binding_cache);
	s_shader_cache *state = (s_shader_cache *)g_shader_storage.binding_cache;
	state->wanted[0] = descriptor;
	if (state->current[0] != descriptor)
		state->descriptors_changed = true;
	vertex_shader_apply(g_shader_storage.binding_cache);
}
#endif
