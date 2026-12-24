#ifndef FLEXIBLE_SURFACE_CALLS_H
#define FLEXIBLE_SURFACE_CALLS_H
/* What cloth and the render queue share to draw the transparent layers of a material: the callbacks for one
   layer, and the calls that set up the shader's inputs, the material pass and the vertex streams. */

#include "base_definitions.h"

/* The callbacks for one layer. Both get the material's tag, two values that are 0 for a transparent layer,
   the stage of the material (15), the layer's number, the index of the thing to draw and its sort record.
   The first one fills the record and returns false if there is nothing to draw; the second one draws. */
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
