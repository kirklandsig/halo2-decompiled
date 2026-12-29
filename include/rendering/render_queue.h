/* The renderer queues visible materials and builds sorted draw records for each stage of drawing (e_render_mode).
   Start with render_queue_add_visible_part for what enters a queue and render_mode_draw_queue for how it is drawn.
   Transparent items wait in a separate queue in render_device.cpp (transparent_queue_new_item, transparent_queue_draw).
   It sorts them by type, then by a sort plane or, without one, by depth.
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

/* The kinds of geometry in s_sort_record::group. Cloth and other surfaces made for the frame have group 0
   (_sort_group_queued_surface in object_widgets.cpp).
   Light transfer sorts first by group and subkey. Other stages compare group after shader and material.
   Particles use their system index as the subkey. Visible parts leave it unwritten despite the comparison.
   Beams, placements and queued surfaces use k_no_sort_subkey. */
enum
{
	_sort_group_rigid = 1,
	_sort_group_skinned = 2,
	_sort_group_effects = 3,  /* particles and beams */
	_sort_group_placed_quads_and_triangles = 4,  /* flat shapes and quads that a level repeats (placement_table.h) */
	k_no_sort_subkey = 0xffff,
};

/* What planar_camera_from_view reads from the start of a view's camera: its place, its axes and its clip distances. */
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
   Only light transfer compares geometry_key. Visible parts of vertex kind zero leave it unwritten.
   object points to the shader inputs of an object's part or to a beam's shared input context. It is 0 for parts of
   the level and for everything else. */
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
		s_shader_pass_variant const *pass;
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

/* Draws an item of the transparent queue. payload is the part of the item from tag on (s_transparent_material_item), or
   the copy of the caller's data that transparent_queue_add_callback puts there. */
typedef void (__stdcall *t_transparent_draw_callback)(void *payload);

/* An item of the transparent queue, as materials and beams fill it in. transparent_items_compare (render_device.cpp)
   puts two items in order. The lower type draws first. Within a type, a sort plane decides if either item has one: the
   other item draws before the plane's owner if it lies across the plane from the camera, and after it if not. A point
   on the plane counts toward its normal's side. If both have a plane, that of the item named first in the comparison
   counts. Without a plane, the farther item draws first, after bias. Flags break ties. */
struct s_transparent_material_item
{
	long type;
	real depth;  /* negated camera depth with any sort bias applied */
	union
	{
		long flags;  /* breaks ties in depth. 0 for materials. */
		long material_tag;  /* what a beam has in its place */
	};
	byte has_sort_plane;  /* The sort uses sort_plane, or the other item's plane, in place of comparing depths. */
	byte unknown0d[3];
	plane3f sort_plane;
	union
	{
		void (__stdcall *callback)(void *);  /* takes the address of tag */
		void (__stdcall *draw_beam)(long const *);  /* takes the address of beam_index */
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

/* Holds the material and sort data that visible_part_get_sort_info finds for a part.
   A sort plane lets the queue compare the other item's position with the camera's side of the plane, within one type
   (s_transparent_material_item).
   The part still needs its own position for tests against another item's plane. */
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

/* Set once water_capture_refraction has looked for a water plane. The renderer clears it before it draws the water. */
extern byte g_water_refraction_capture_checked;

/* Allocates the memory of the three render queues and empties them. A failed allocation goes unreported. */
void __fastcall render_queues_initialize(void);

/* Frees each allocated queue and clears its pointer. The counts and capacities stay unchanged. */
void __fastcall render_queues_dispose(void);

/* Queues a material with callbacks that build and draw its records. group is the view, lit or shadow caster queue,
   never _render_queue_lit_only, which is no queue. NONE and full queues skip the material.
   screen_size_or_pass supplies a screen size in pixels. Visible parts use a scaled size. Some callers use a fixed
   size for full detail. Only the function itself reuses the word for the pass group number.
   The size, scaled by detail_level (e_material_detail_level), selects a group of shader passes.
   _material_detail_always_best selects the first group at any size.
   The queue requests the first pass of each stage in (the pass group's stages & and_mask) | or_mask.
   fill can reject the record. */
void __fastcall render_queue_add_material(
	short group, long tag, real screen_size_or_pass, long detail_level, long unused_part_type,
	dword and_mask, dword or_mask, t_record_fill fill, dword draw, void *geometry_handle);

/* Queues a part of visible geometry entry index for the view or a light. group is an e_render_queue.
   NONE for material_override keeps the part's own material. The part needs a material of its own even with an override,
   and a part of a type that is not drawn is skipped. So is an overlay (an override whose first pass group has the
   object overlay stage) on a part whose own material draws in the last stage before the lights or in the transparent
   one, but in neither the offscreen nor the lightmap stage.
   weight is a quarter of the adjusted screen size in pixels, rounded down and clamped to a byte. Split screen
   reduces object sizes. Level instances with a radius below 0.13 units count as 1.75 times their projected size.
   All parts of the entry share the weight, and attached objects use their parent's diameter.
   First-person lighting copies entries but reuses the weights already in their destination slots.
   force admits purely transparent parts to the view's or the light's regular queues and skips the view's separate
   transparent item. A light can queue both receiver and caster records unless group is _render_queue_lit_only. */
void __fastcall render_queue_add_visible_part(
	long index, long part_index, long group, byte weight, s_visible_part_sort_context const *context,
	long material_override, bool force, dword and_mask, dword or_mask);

/* Returns true if the callback enters the queue at the depth of position, or false if the queue is full.
   The callback gets a copy of size bytes of data. size must be between 0 and 64 bytes.
   The queue does not check it. */
bool __fastcall transparent_queue_add_callback(
	long size, point3f const *position, t_transparent_draw_callback callback, void const *data);

/* Returns true if the current stage mask has no bit set for the stage. Restoring a saved mask can leave sources
   in the queue whose stages the mask does not include (s_record_sources in render_queue_sources.h). */
bool __fastcall render_queue_stage_is_empty(long stage, s_record_sources const *sources);

/* Resets the shader state and draws the queue if the current mode uses one. The fog stage draws only
   for a separate fog plane, transparent objects or first-person geometry. */
void __fastcall render_mode_draw_queue(void);

/* Returns the default shader variant of a material for a stage, or NONE to skip the stage. pass is the group of
   passes, as in t_record_fill. The geometry can override either result. */
long __fastcall material_stage_choose_variant(long tag, long stage, long pass, bool is_model, bool for_first_person);

/* Builds a draw record for placed flat shapes, quads or triangles, and returns true if the batch has loaded
   geometry, vertices and a usable vertex shader. */
bool __stdcall placement_flat_shapes_fill_record(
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

/* Requests the full-size bitmap ahead of its use, at raised priority and without asking to wait. Returns the texture,
   or NULL if it is not ready or the request fails. */
D3DTexture *__fastcall bitmap_predict_texture(s_bitmap_data *bitmap);

/* Sets the direction, distance fade, waves and color for the water plane's vertex shader. Also sets its fog
   color. */
void __fastcall water_set_vertex_constants(s_water_plane_view const *state);

/* Rotates the bump offsets of texture stages 1 to 3 by camera heading plus wave angle.
   Each stage uses its own ripple_strength. Stage 2 negates it. */
void __fastcall water_set_ripple_matrices(s_water_plane_view const *state);

/* Draws a colorless quad to count visible water pixels. Returns the full screen pixel count for comparison.
   Ignores both callback arguments. */
long __stdcall water_draw_visibility_quad(s_visibility_slot *slot, byte *data);

/* Tries to draw the level's first water plane and always returns true, even when nothing draws.
   With render set and a nonzero mesh angle, it requests the material's textures. Drawing also requires loaded
   geometry, a material and a visibility test that does not hide the water. clear asks for alpha to be cleared before
   the draw. */
bool __stdcall water_render(bool render, bool clear);

#endif
