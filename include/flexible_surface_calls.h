/* Cloth and other queued surfaces use the material's transparent passes in layer order. */

#ifndef FLEXIBLE_SURFACE_CALLS_H
#define FLEXIBLE_SURFACE_CALLS_H

#include "base_definitions.h"

/* The test fills a surface's sort record and returns true to draw that layer.
   The draw callback receives the filled record. The handle identifies the surface.
   For each transparent layer the queue passes zero for context and group. */
typedef bool (__stdcall *surface_render_test)(
	long tag, long context, long group, long stage, long entry, long handle, void *record);
typedef void (__stdcall *surface_render_draw)(
	long tag, long context, long group, long stage, long entry, long handle, void *record);

/* Tests the transparent passes in the material's first group in order.
   This group gives the highest level of detail. Each time fill returns true,
   it immediately calls submit to draw that layer. submission points to the material tag
   followed by the surface handle. */
void material_draw_transparent_layers(void *submission, surface_render_test fill, surface_render_draw submit);

/* Returns true if it selects a usable variant for the stage and fills the sort record for drawing.
   Returns false if the stage has no usable variant. */
bool __stdcall render_queue_fill_surface_record(
	long tag, long context, long detail_pass, long stage, long stage_entry_index, long handle, void *record);

/* Applies the pass and loads its vertex program. With tag NONE the pass uses the default material,
   but the program lookup still uses the supplied tag. */
void material_pass_select(long tag, long group, long variant, long stage, long pass_index);

#endif
