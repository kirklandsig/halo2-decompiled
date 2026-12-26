/* The render queues. */

#ifndef RENDER_QUEUE_H
#define RENDER_QUEUE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include <xtl.h>
#include "shader_pass_records.h"

struct s_planar_camera_source;
struct s_planar_camera;
struct s_bitmap_data;
struct s_record_sources;
struct s_visibility_slot;
struct s_water_plane_view;

/* s_sort_record::group and subkey order the records in the light transfer stage only. */
enum
{
	_sort_group_rigid = 1,
	_sort_group_skinned = 2,
	_sort_group_effects = 3,  /* particles and beams */
	_sort_group_placed_quads = 4,
	k_no_sort_subkey = 0xffff,
};

/* What one source draws in one stage. index is the place of the source in its queue, key the low word of
   its material's tag index. shader_block is the address of the shader variant, and geometry_key groups
   records by geometry for sorting. object is the first word of the draw context, or 0. */
struct s_sort_record
{
	word index;
	word key;
	byte material_variant;
	byte group;
	word subkey;
	word vertex_shader_variant;
	word unknown0a;
	dword geometry_key;
	union { dword shader_block; s_shader_pass_program_view const *pass; };
	dword object;
};

/* Makes the draw record of a material for a stage, or returns false when there is nothing to draw. Entry counts the
   passes that the material makes in the stage. context and handle are those that the material was queued with. */
typedef bool (__stdcall *t_record_fill)(
	long tag, void *context, long pass, long stage, long entry, void *handle, s_sort_record *record);

typedef void (__stdcall *t_transparent_draw_callback)(void *payload);

enum
{
	/* The type of most transparent items. Those of a lower type are drawn before all others, and the materials of parts
	   can ask for the types 0 to 2 (render_sort_type_from_flags). */
	k_transparent_type_usual = 3,
};

/* An item of the transparent queue, whose items are drawn from back to front. */
struct s_transparent_material_item
{
    long type;
    real depth;
    union { long flags; long material_tag; };
    byte active;  /* sorted by sort_plane instead of position */
    byte unknown0d[3];
    plane3f sort_plane;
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

/* What visible_part_get_sort_info finds out about a visible part. With active set, the part is sorted by the
   plane instead of its position. */
struct s_visible_part_sort_context
{
	long material;
	point3f position;
	real sort_depth_bias;
	byte active;
	byte unknown15[3];
	plane3f plane;
	real priority;
};
CHECK_SIZE(s_visible_part_sort_context, 0x2c);

/* Builds the camera for the visibility search from a view's camera and its projection, an
   s_projection_storage. */
void __fastcall planar_camera_from_view(
	s_planar_camera_source const *source, s_planar_camera *state, byte const *view);

/* Asks the texture cache for the texture of a bitmap ahead of its use. */
D3DTexture *__fastcall bitmap_predict_texture(s_bitmap_data *bitmap);

/* Picks the shader variant a material uses in a stage, or NONE when it draws nothing there. */
long __fastcall material_stage_choose_variant(long tag, long stage, long pass, bool is_model, bool for_first_person);

/* Fills the draw record of a batch of placed flat shapes if its geometry is loaded. */
bool __stdcall placement_geometry_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Fills the draw record of a batch of placed models if the model and the batch are loaded. They
   draw nothing into the offscreen target. */
bool __stdcall placement_model_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Fills the draw record of a batch of placed quads if its geometry is loaded. The type
   chooses the vertex program. */
bool __stdcall placement_quads_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Allocates the memory of the three render queues. */
void __fastcall render_queues_initialize(void);

/* Frees each allocated queue and clears its pointer. The counts and capacities stay unchanged. */
void __fastcall render_queues_dispose(void);

/* Tests the stage mask before any source tries to fill a draw record. */
bool __fastcall render_queue_stage_is_empty(long bit, s_record_sources const *data);

/* Draws the queued materials of the current render mode after resetting the shader state. */
void __fastcall render_mode_draw_queue(void);

/* Sets the vertex shader constants of the water plane: a direction from two angles, how it fades between
   two distances, its waves and its color. Its fog color is set as well. */
void __fastcall water_set_vertex_constants(s_water_plane_view const *state);

/* Draws the water plane as a quad that writes no color, so that its visible pixels can be counted. Returns
   the number of pixels that counts as fully visible. */
long __stdcall water_draw_visibility_quad(s_visibility_slot *slot, byte *data);

/* Turns the bump offsets of texture stages 1 to 3 by the heading of the camera and the angle of the waves.
   ripple_strength holds a strength for each of these stages. */
void __fastcall water_set_ripple_matrices(s_water_plane_view const *state);

/* Queues a material. draw is the address of the function that draws its records, and the masks change the stages that
   it draws in. The screen size and the detail level (e_material_detail_level) choose the pass. kind is not used. */
void __fastcall render_queue_add_material(
	short group, long tag, real screen_size_or_pass, long detail_level, long kind,
	dword and_mask, dword or_mask, t_record_fill fill, dword draw, void *handle);

/* Queues an item that draws itself: the callback gets a copy of the data (up to 0x40 bytes). Returns false if the queue
   is full. */
bool __fastcall transparent_queue_add_callback(
	long size, point3f const *position, t_transparent_draw_callback callback, void const *data);

/* Queues a visible part for the view, where its transparent stage gets an item of its own unless force is
   set, or for a light, where it can be both a receiver and a caster. */
void __fastcall render_queue_add_visible_part(
	long index, long part_index, long group, byte weight, s_visible_part_sort_context const *context,
	long material_override, bool force, dword and_mask, dword or_mask);

/* With rendering enabled and a nonzero mesh angle, tries to draw the first water plane and requests its
   textures even if the visibility or geometry test fails. */
bool __stdcall water_render(bool render, bool clear);

extern byte g_water_refraction_captured;

#endif
