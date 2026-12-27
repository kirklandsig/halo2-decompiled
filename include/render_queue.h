/* The renderer queues visible materials and builds sorted draw records for each stage of drawing (e_render_mode).
   Start with render_queue_add_visible_part for what enters a queue and render_mode_draw_queue for how it is drawn.
   A separate queue sorts transparent items by type, plane and depth.
   The file also has the camera of the visibility search, the requests for textures ahead of use, and the water plane,
   which uses the reflection and refraction textures. */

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

/* Light transfer sorts by group and subkey first. Particles use their system index as the subkey.
   k_no_sort_subkey marks a record with no secondary key. Other stages compare group after shader
   and material. */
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

/* Describes what one source (a queued material with its geometry) draws in one stage.
   When the queue collects records for sorting, index is the source's place in the queue and key is the low
   word of its material's tag index. material_draw_transparent_layers leaves both fields unset.
   material_variant selects a variant of the shader pass.
   shader_block is the address stored in pass. Visible parts store the selected variant's address.
   render_queue_fill_surface_record stores the start of the variant array even when it selects another variant.
   geometry_key groups records by geometry for sorting. object points to the shader inputs of a visible part or the
   shared shader input context of a beam. Other sources set it to 0. */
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

/* Builds the draw record of one queued material (tag) for a stage and returns true to keep the record.
   Returns false to omit it. A material's template has a group of shader passes for each level of detail.
   Within each group it has a list of passes for each stage.
   pass selects the group, stage the list (e_render_mode) and entry the shader pass in it. The callback chooses that
   pass's variant, which is its program for one kind of geometry or light.
   context holds the number of the render mode's queue (e_render_queue) in place of a pointer. handle is what the
   material was queued with and tells the callback which geometry it is for. */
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
	byte has_sort_plane;  /* use sort_plane in place of the depth comparison */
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
	void *geometry_handle;
	byte payload_tail[0x64 - 0x2c];  /* rest of the callback payload after tag and geometry_handle */
	point3f position;
};
CHECK_SIZE(s_transparent_material_item, 0x70);
CHECK_OFFSET(s_transparent_material_item, type, 0);
CHECK_OFFSET(s_transparent_material_item, depth, 4);
CHECK_OFFSET(s_transparent_material_item, material_tag, 8);
CHECK_OFFSET(s_transparent_material_item, draw_beam, 0x20);
CHECK_OFFSET(s_transparent_material_item, beam_index, 0x24);
CHECK_OFFSET(s_transparent_material_item, position, 0x64);

/* Holds the material and sorting information that visible_part_get_sort_info finds for a part.
   With has_sort_plane set, the sort tests the other item's position and the camera against this plane
   in place of comparing depths. The part's position is still available for tests against another plane. */
struct s_visible_part_sort_context
{
	long material;
	point3f position;
	real sort_depth_bias;
	byte has_sort_plane;
	byte unknown15[3];
	plane3f plane;
	real detail_size_scale;  /* Multiplies the projected size when choosing a group of shader passes. */
};
CHECK_SIZE(s_visible_part_sort_context, 0x2c);

extern byte g_water_refraction_capture_checked;

/* Allocates the memory of the three render queues. */
void __fastcall render_queues_initialize(void);

/* Frees each allocated queue and clears its pointer. The counts and capacities stay unchanged. */
void __fastcall render_queues_dispose(void);

/* Queues a material with the callbacks that build and draw its records. group selects the render queue.
   The function skips queue NONE and full queues. It ignores the part type.
   screen_size_or_pass supplies the size used to choose a group of shader passes by detail.
   Visible parts use a scaled size in pixels. Some callers supply a fixed size for full detail.
   The selected pass group number replaces the size in the same word.
   The source requests the stages (pass group's stages & and_mask) | or_mask.
   The fill callback can still reject a record for a requested stage.
   geometry_handle becomes handle in t_record_fill. The callback gets the queue number in context. */
void __fastcall render_queue_add_material(
	short group, long tag, real screen_size_or_pass, long detail_level, long unused_part_type,
	dword and_mask, dword or_mask, t_record_fill fill, dword draw, void *geometry_handle);

/* Queues a part of visible geometry entry index. weight is a quarter of its projected diameter in pixels,
   rounded down and clamped to a byte. NONE for material_override keeps the part's own material.
   For the view, force keeps even a purely transparent part in the regular queue and skips its separate
   transparent item. For a light, the part can be both a receiver and a caster. */
void __fastcall render_queue_add_visible_part(
	long index, long part_index, long group, byte weight, s_visible_part_sort_context const *context,
	long material_override, bool force, dword and_mask, dword or_mask);

/* Returns true if the callback enters the queue at the depth of position, or false if the queue is full.
   The callback gets a copy of size bytes of data. size must be between 0 and 64 bytes.
   The queue does not check it. */
bool __fastcall transparent_queue_add_callback(
	long size, point3f const *position, t_transparent_draw_callback callback, void const *data);

/* Returns true if no source in this batch requests the stage. */
bool __fastcall render_queue_stage_is_empty(long stage, s_record_sources const *sources);

/* Resets the shader state and draws the queue if the current mode uses one. The fog stage draws only
   for a separate fog plane, transparent objects or first-person geometry. */
void __fastcall render_mode_draw_queue(void);

/* Returns the default shader variant of a material for a stage, or NONE to skip the stage. pass is the group of
   passes, as in t_record_fill. The geometry can override either result. */
long __fastcall material_stage_choose_variant(long tag, long stage, long pass, bool is_model, bool for_first_person);

/* Builds a draw record for placed flat shapes and returns true if the batch has loaded geometry,
   vertices and a usable vertex shader. */
bool __stdcall placement_geometry_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds a record for placed models and returns true when the stage can draw the batch.
   Returns false for the offscreen pass or if the model, batch or vertex shader is unavailable. */
bool __stdcall placement_model_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds a record for placed quads and returns true if the batch has vertices, loaded geometry
   and the vertex shader for its type. */
bool __stdcall placement_quads_fill_record(
	long tag, long context, long pass, long stage, long entry, long handle, s_sort_record *out);

/* Builds the camera and frustum for the visibility search. The projection is an s_projection_storage whose
   rectangle supplies the four corners of the view. */
void __fastcall planar_camera_from_view(
	s_planar_camera_source const *source, s_planar_camera *camera, byte const *projection);

/* Requests the full-size bitmap ahead of its use, at raised priority and without waiting. Returns the texture, or
   NULL if it is not ready. */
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

/* Tries to draw the level's first water plane and always returns true, even when nothing draws.
   With render set and a nonzero mesh angle, it requests the material's textures. Drawing also requires
   visibility, geometry and a material. clear asks for alpha to be cleared before the draw. */
bool __stdcall water_render(bool render, bool clear);

#endif
