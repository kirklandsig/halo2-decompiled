/* The renderer queues visible materials and builds sorted draw records for each pass. A separate queue draws
   transparent items back to front. Water uses the reflection and refraction textures. */

#ifndef RENDER_QUEUE_H
#define RENDER_QUEUE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include <xtl.h>
#include "shader_pass_records.h"

enum
{
	/* Most transparent items have this type. Materials can select types 0 to 2 instead
	   (render_sort_type_from_flags). Lower types draw first. */
	k_transparent_type_usual = 3,
};

/* Light transfer sorts by group and subkey first. Other stages compare group after shader and material. */
enum
{
	_sort_group_rigid = 1,
	_sort_group_skinned = 2,
	_sort_group_effects = 3,  /* particles and beams */
	_sort_group_placed_quads = 4,
	k_no_sort_subkey = 0xffff,
};

/* The camera prefix supplies the view axes and clip distances. */
struct s_planar_camera_source
{
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown24[0x40 - 0x24];
	real near_distance;
	real far_distance;
};
struct s_planar_camera;
struct s_bitmap_data;
struct s_record_sources;
struct s_visibility_slot;
struct s_water_plane_view;

/* What one source draws in one stage. index is the place of the source in its queue, key the low word of
   its material's tag index. shader_block is the address of the shader variant, and geometry_key groups
   records by geometry for sorting. object points to the shader inputs of a visible part or the shared
   shader input context of a beam. Other sources set it to 0. */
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
	union
	{
		dword shader_block;
		s_shader_pass_program_view const *pass;
	};
	dword object;
};
CHECK_SIZE(s_sort_record, 0x18);

/* Returns false to omit the record. context is the active render mode's queue group.
   The queued material source supplies handle.
   pass selects a group of stages and entry selects a pass within the stage. */
typedef bool (__stdcall *t_record_fill)(
	long tag, void *context, long pass, long stage, long entry, void *handle, s_sort_record *record);

typedef void (__stdcall *t_transparent_draw_callback)(void *payload);

/* The transparent queue draws lower types first. Within a type, items across a sort plane from the
   camera draw before the plane. Without a plane, the farthest draws first and flags break depth ties. */
struct s_transparent_material_item
{
	long type;
	real depth;  /* negated camera depth with any sort bias applied */
	union
	{
		long flags;
		long material_tag;
	};
	byte active;  /* sorted by sort_plane instead of position */
	byte unknown0d[3];
	plane3f sort_plane;
	union
	{
		void (__stdcall *callback)(void *);
		void (__stdcall *draw_beam)(long const *);
	};
	union
	{
		long tag;
		long beam_index;
	};
	void *context;
	byte payload_tail[0x64 - 0x2c];  /* rest of the callback payload after tag and context */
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

extern byte g_water_refraction_capture_checked;

/* Allocates the memory of the three render queues. */
void __fastcall render_queues_initialize(void);

/* Frees each allocated queue and clears its pointer. The counts and capacities stay unchanged. */
void __fastcall render_queues_dispose(void);

/* Supply the screen size in pixels in screen_size_or_pass. The selected detail pass replaces it locally.
   Queues the callbacks with the stage mask (stages & and_mask) | or_mask. Skips group NONE and full queues.
   Ignores kind. */
void __fastcall render_queue_add_material(
	short group, long tag, real screen_size_or_pass, long detail_level, long kind,
	dword and_mask, dword or_mask, t_record_fill fill, dword draw, void *context);

/* Queues a part of visible geometry entry index. weight is a quarter of its projected diameter in pixels,
   rounded down and clamped to a byte. NONE for material_override keeps the part's own material.
   For the view, force keeps even a purely transparent part in the regular queue and skips its separate
   transparent item. For a light, the part can be both a receiver and a caster. */
void __fastcall render_queue_add_visible_part(
	long index, long part_index, long group, byte weight, s_visible_part_sort_context const *context,
	long material_override, bool force, dword and_mask, dword or_mask);

/* Queues the callback at the depth of position. The callback gets a copy of size bytes of data.
   size must be between 0 and 64 bytes. The queue does not check it. Returns false when full. */
bool __fastcall transparent_queue_add_callback(
	long size, point3f const *position, t_transparent_draw_callback callback, void const *data);

/* Returns true if no source in this batch requests the stage. */
bool __fastcall render_queue_stage_is_empty(long stage, s_record_sources const *sources);

/* Resets the shader state and draws the queue if the current mode uses one. The fog stage draws only
   for a separate fog plane, transparent objects or first-person geometry. */
void __fastcall render_mode_draw_queue(void);

/* Picks the shader variant a material uses in a stage, or NONE when it draws nothing there. */
long __fastcall material_stage_choose_variant(long tag, long stage, long pass, bool is_model, bool for_first_person);

/* Builds a draw record for placed flat shapes. Returns false for missing geometry, an empty batch or an
   unavailable vertex shader. */
bool __stdcall placement_geometry_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds a record for placed models. Returns false for the offscreen pass or if the model, batch or vertex shader
   is unavailable. */
bool __stdcall placement_model_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds a record for placed quads. Returns false without vertices, loaded geometry or the vertex shader for this
   type. */
bool __stdcall placement_quads_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds the camera and frustum for the visibility search. The projection is an s_projection_storage whose
   rectangle supplies the four corners of the view. */
void __fastcall planar_camera_from_view(
	s_planar_camera_source const *source, s_planar_camera *camera, byte const *projection);

/* Requests the full-size bitmap at raised priority without waiting. Returns the texture or NULL
   if it is not ready. */
D3DTexture *__fastcall bitmap_predict_texture(s_bitmap_data *bitmap);

/* Sets the direction, distance fade, waves and color for the water plane's vertex shader. Also sets its fog
   color. */
void __fastcall water_set_vertex_constants(s_water_plane_view const *state);

/* Turns the bump offsets of texture stages 1 to 3 by the heading of the camera and the angle of the waves.
   ripple_strength holds a strength for each of these stages. */
void __fastcall water_set_ripple_matrices(s_water_plane_view const *state);

/* Draws a colorless quad to count visible water pixels. Returns the full screen pixel count for comparison.
   Ignores both callback arguments. */
long __stdcall water_draw_visibility_quad(s_visibility_slot *slot, byte *data);

/* When enabled and the first plane has a nonzero mesh angle, requests its textures even if visibility or geometry
   prevents drawing. clear requests an alpha clear before the draw. Always returns true. */
bool __stdcall water_render(bool render, bool clear);

#endif
