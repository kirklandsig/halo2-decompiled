/* Draws a surface with the shader passes of its material: cloth, the rings of hills and bomb sites, and visible
   parts of models and levels.
   material_draw_transparent_layers draws the transparent passes of a surface one after another.
   render_queue_fill_surface_record chooses the shader variant for one pass. material_pass_select
   applies a pass before the caller draws the geometry. */

#ifndef MATERIAL_SURFACE_PASSES_H
#define MATERIAL_SURFACE_PASSES_H

#include "base_definitions.h"

/* The two callbacks for one pass of a surface. The test fills the surface's sort record, an s_sort_record
   (render_queue.h), and returns true to draw that pass. The draw callback receives the filled record.
   tag is the material and handle identifies the surface. context is the number of a render queue (e_render_queue).
   group is a level of detail of the material, stage a render mode (render_modes.h) and pass_index
   the place in the list of passes for that stage. For each transparent layer
   material_draw_transparent_layers passes zero for context, the view's queue, and for group. */
typedef bool (__stdcall *surface_render_test)(
	long tag, long context, long group, long stage, long pass_index, long handle, void *record);
typedef void (__stdcall *surface_render_draw)(
	long tag, long context, long group, long stage, long pass_index, long handle, void *record);

/* Draws the transparent passes, or layers, in the material's first group, which gives the highest level of
   detail. Goes through them in order and calls submit to draw a layer as soon as fill returns true for it.
   submission points to the material tag followed by the surface handle. */
void material_draw_transparent_layers(void *submission, surface_render_test fill, surface_render_draw submit);

/* Selects the shader variant of one pass and fills the surface's sort record with it for drawing.
   Returns false if that variant is NONE. The pass is then skipped. */
bool __stdcall render_queue_fill_surface_record(
	long tag, long context, long group, long stage, long pass_index, long handle, void *record);

/* Applies one pass of a material and loads its vertex program. variant is the material_variant of the sort record.
   tag must name a material. For NONE the pass would use the default material, but the vertex program is still
   looked up by tag. */
void material_pass_select(long tag, long group, long variant, long stage, long pass_index);

#endif
