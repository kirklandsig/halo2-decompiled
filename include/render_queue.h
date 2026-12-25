/* The render queues. */

#ifndef RENDER_QUEUE_H
#define RENDER_QUEUE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include <xtl.h>

struct s_planar_camera_source;
struct s_planar_camera;
struct s_bitmap_data;
struct s_sort_record;
struct s_record_sources;
struct s_visibility_slot;
struct s_water_plane_view;

/* An item of the transparent queue, whose items are drawn from back to front. */
struct s_transparent_material_item
{
    long type;
    real depth;
    union { long flags; long material_tag; };
    byte active;
    byte unknown0d[0x13];
    union
    {
        void (__stdcall *callback)(void *);
        void (__stdcall *draw_beam)(long const *);
    };
    union { long tag; long beam_index; };
    void *context;
    byte unknown2c[0x38];
    point3f position;
};
CHECK_SIZE(s_transparent_material_item, 0x70);
CHECK_OFFSET(s_transparent_material_item, type, 0);
CHECK_OFFSET(s_transparent_material_item, depth, 4);
CHECK_OFFSET(s_transparent_material_item, material_tag, 8);
CHECK_OFFSET(s_transparent_material_item, draw_beam, 0x20);
CHECK_OFFSET(s_transparent_material_item, beam_index, 0x24);
CHECK_OFFSET(s_transparent_material_item, position, 0x64);

struct s_visible_part_sort_context
{
    long material;
    point3f position;
    real sort_depth_bias;
    byte active;
    byte unknown15[3];
    real plane[4];
    real priority;
};

/* Builds the camera for the visibility search from a view's camera and its projection block, which has the
   clip rectangle at 0x68. */
void __fastcall planar_camera_from_view(
	s_planar_camera_source const *source, s_planar_camera *state, byte const *view);

/* Asks the texture cache for the texture of a bitmap ahead of its use. */
D3DTexture *__fastcall bitmap_predict_texture(s_bitmap_data *bitmap);

/* Picks the shader variant a material uses in a stage, or -1 when it draws nothing there. */
long __fastcall material_stage_choose_variant(long tag, long stage, long pass, bool first, bool second);

/* Fills the draw record of a batch of placed flat shapes (types 1 and 2) if its geometry is loaded. */
bool __stdcall placement_geometry_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Fills the draw record of a batch of placed models (type 0) if the model and the batch are loaded. They
   draw nothing in stage 1. */
bool __stdcall placement_model_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Fills the draw record of a batch of placed quads (types 3 to 5) if its geometry is loaded. The type
   chooses the vertex program. */
bool __stdcall placement_quads_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Allocates the three render queues, for 2560, 1024 and 512 sources of 24 bytes. */
void __fastcall render_queues_initialize(void);

/* Frees each allocated queue and clears its pointer. The counts and capacities stay unchanged. */
void __fastcall render_queues_dispose(void);

/* Tests the stage mask before any source tries to fill a draw record. */
bool __fastcall render_queue_stage_is_empty(long bit, s_record_sources const *data);

/* Draws the queued materials of the current render mode after resetting the shader state. The mask has the
   modes that draw from a queue. Mode 16 also needs fog mode 3, or transparent or first-person objects
   being drawn. */
void __fastcall render_mode_draw_queue(void);

/* Sets the vertex shader constants of the water plane: a direction from two angles, how it fades between
   two distances, its waves and its color. Its fog color is set as well. */
void __fastcall water_set_vertex_constants(s_water_plane_view const *state);

/* Draws the water plane as a quad that writes no color, so that its visible pixels can be counted. Returns
   640 * 480, the number of pixels that counts as fully visible. */
long __stdcall water_draw_visibility_quad(s_visibility_slot *slot, byte *data);

/* Turns the bump offsets of texture stages 1 to 3 by the heading of the camera and the angle of the waves.
   The water plane has a strength for each stage from 0x68 on; that of stage 2 works the other way
   round. */
void __fastcall water_set_ripple_matrices(s_water_plane_view const *state);

/* Group 0 queues a visible part for the view and sorts stage 15 separately unless force is set. */
void __fastcall render_queue_add_visible_part(
	long index, long part_index, long group, byte weight, s_visible_part_sort_context const *context,
	long material_override, bool force, dword and_mask, dword or_mask);

/* With rendering enabled and a nonzero mesh angle, tries to draw the first water plane and requests its
   textures even if the visibility or geometry test fails. */
bool __stdcall water_render(bool render, bool clear);

extern byte g_water_refraction_captured;

#endif
