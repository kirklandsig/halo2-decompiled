#ifndef FLEXIBLE_SURFACE_CALLS_H
#define FLEXIBLE_SURFACE_CALLS_H
#include "base_definitions.h"

typedef bool (__stdcall *surface_render_test)(long, long, long, long, long, long, void *);
typedef void (__stdcall *surface_render_draw)(long, long, long, long, long, long, void *);
void material_draw_transparent_layers(void *, surface_render_test, surface_render_draw);
bool __stdcall render_queue_fill_surface_record(long, long, long, long, long, long, void *);
void shader_inputs_set_context(void *);
void vertex_compression_set_constants(real const *bounds, long flags);
void material_pass_select(long, long, long, long, long);
void vertex_streams_reset(void *);
void __stdcall vertex_shader_apply(void *);
#endif
