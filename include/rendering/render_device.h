/* The renderer draws views into the frame buffer or a texture. This interface covers the device and its frame buffers,
   views and render targets, textures, vertex programs, shader passes, the queues of visible and transparent items, placed
   models, sprites, light beams, contrails, weather, screen effects, interface quads and text, under a heading each.
   Start with render_device_initialize for setup. Follow frame_apply_parameters,
   render_view_draw_scene and back_buffer_swap to see how a frame reaches the screen.
   Shader passes bind vertex streams and textures. Transparent draws are sorted by type,
   then by a plane or by depth. */

#ifndef RENDER_DEVICE_H
#define RENDER_DEVICE_H

#include "base_definitions.h"
#include "vertex_inputs.h"
#include "visible_geometry_list.h"
#include <xtl.h>

/* The high byte of a flare color holds its alpha. */
#define k_flare_alpha_shift 24

/* Lights, sprites and decals fall back to this image in the default flat bitmap tag. */
#define k_default_flat_bitmap_index 1

/* Texture addressing, smoothing and mipmap selection (which size of the image to sample).
   Modes 5 through 7 repeat modes 1 through 3. */
enum e_texture_sampling_mode
{
	_texture_sampling_repeat = 0,
	_texture_sampling_clamp = 1,  /* the edge goes on outside */
	_texture_sampling_border = 2,  /* outside is the border color */
	_texture_sampling_clamp_unsmoothed = 3,  /* one level only */
	_texture_sampling_clamp_one_level = 4,
	_texture_sampling_clamp_again = 5,
	_texture_sampling_border_again = 6,
	_texture_sampling_clamp_unsmoothed_again = 7,
};

enum
{
	k_compressed_positions_flag = 1,
	k_compressed_texture_coordinates_flag = 2,
};

/* The primitives that push_buffer_draw_vertices can draw */
enum e_push_buffer_primitive
{
	_push_buffer_points = 0,
	_push_buffer_lines = 1,
	_push_buffer_triangles = 2,
	_push_buffer_quads = 3,
	_push_buffer_triangle_strip = 4,
	k_push_buffer_primitive_count,
};

/* A layout number followed by input type and format pairs.
   Type 0xfe skips the byte count in the format field. Type 0xff ends the layout. */
enum
{
	k_vertex_layout_count = 63,
	k_vertex_layout_bytes = 1 + 2 * k_vertex_layout_element_limit
};

#define k_shader_scale_for_full_detail 10000.0f

struct short_rectangle2d;
struct color4f;
struct s_bitmap_view;
struct s_bitmap_element;
struct s_shader_pass_state;
struct s_shader_cache;
struct s_transparent_queue_item;
struct s_stream_description;
union point3f;
struct s_render_transform_record;
union vector3f;
struct D3DSurface;
struct s_render_device_settings;
struct s_filter_vector;
struct transform4x3f;
struct s_render_frame_parameters;
struct s_sprite_strip_point;
struct s_saved_frame_view;
struct s_transparent_queue_state;
struct s_visible_part_sort_context;

extern byte g_light_shader_rendering; /* Set while a light's own shader draws the texture that the light projects. */
extern real g_render_viewport_scale; /* Scaled views use it clamped to 1/16 through 1. Small views and a
                                        replacement object camera draw at full scale. */
extern s_transparent_queue_state g_transparent_queue;
extern byte const g_vertex_stream_descriptor_table[k_vertex_layout_count][k_vertex_layout_bytes];
extern byte g_render_shader_state_dirty; /* Set when other drawing can change shader state.
                                           The next shader pass sets the default states again. */
extern byte g_sprite_render_state_dirty; /* The next sprite strip without scene fading restores the default states. */
extern real g_fog_gamma_weight; /* Positive weights blend toward g_fog_gamma, fully at 1,
                                  for a full-screen view with at most one player view. */
extern real g_fog_gamma;
extern byte g_object_shadows_rendering; /* Set while the shadows of objects are drawn. Nothing reads it. */
extern void *g_render_device;

/* Device and frame buffers */

/* Initializes the device, palettes, targets, font bitmap and default states unless ready.
   Even on failure, initializes timed effects, geometry and texture caches, visibility tests
   and bloom. Only success sets the ready flag. */
void render_device_initialize();

/* Creates or resets the device and returns whether it exists, even if a reset fails.
   Stores an invalid interval as 1 but sends 0. An existing device uses flicker filter 3
   for levels outside 0 through 5. */
bool __fastcall render_device_configure(s_render_device_settings const *settings);

/* Shows one blank frame and returns true if it creates the temporary device.
   It reads the video settings before creation and releases the device after the swap.
   Creation failure returns false. */
__declspec(noinline) bool render_device_show_blank_frame();

/* Releases the frame buffers, small targets, placeholder textures, transparent queue, font bitmap,
   caches and device. If the timed effects exist, it clears them and marks the allocated screen
   copy for release unless its release is already pending. */
void render_device_dispose();

/* Gets the back, front and depth buffers and returns true if all required surfaces and textures exist.
   It makes textures that read from the buffers. Allocation failures set the result to false.
   The back buffer and the depth surface must exist. The depth setup still reads them
   after a failed surface check. */
bool __fastcall frame_buffers_create();

/* Releases the back, front and depth buffers and frees the textures made on them. */
void __fastcall frame_buffers_release(void);

/* Resets timed screen effects, bloom settings, cached glyphs and visibility tests for a new map. */
void render_map_begin();

/* Invalidates cached glyph entries and forgets the map's global rendering data. */
void render_map_end();

/* Creates the pool that keeps each object's lighting from frame to frame. */
void __fastcall object_render_state_pool_create(void);

/* Starts the frame and updates the caches and gamma ramp. Positive fog weights, capped at 1,
   blend toward fog gamma when the stored view covers 640 by 480 pixels at the origin and
   there is at most one player view. Gamma below 0.1 becomes 1. */
void __fastcall frame_apply_parameters(s_render_frame_parameters const *parameters);

/* Draws the overlay and presents the frame. For a copy before the overlay, supply an
   s_bitmap_element with 32-bit color storage, optional alpha and no mipmaps, or 0 to skip.
   A nonzero low byte of read_depth_buffer selects depth instead of color.
   The source must have four bytes per pixel. Both display and bitmap bounds limit the copy. */
void __fastcall back_buffer_swap(long bitmap_address, long read_depth_buffer);

/* Counts a vertical blank, the interval between screen refreshes. When the swap count in
   vblank_data changes, returns the number of blanks since the last change. Otherwise returns zero. */
long __fastcall render_device_count_vblanks(void const *vblank_data);

/* Saves the overlay for buffer swaps. Keep the packed grayscale bytes valid until
   replaced or disabled with address 0. Drawing requires bounds inside the 640 by 480
   screen and a four-byte back buffer pixel. It multiplies each byte by brightness_scale
   and clamps the result to 0 through 255. */
void __fastcall screen_overlay_set_image(short_rectangle2d const *bounds, long pixels, long brightness_scale);

/* Views, render targets and depth */

/* Makes a saved view the current one and resets the draw states. */
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);

/* Finishes the view, clearing alpha for split screen, and restores the previous view if there is one. */
void __fastcall view_stack_pop();

/* Draws the scene once or draws the far layer followed by the near layer.
   Two layers require full-screen depth blur, a positive split distance, a screen copy target
   and a frame mode that allows screen effects. Small views and skip_bloom_flares_and_depth_blur
   use a single pass. Scenario screen effects have separate checks. */
void __fastcall render_view_draw_scene(bool skip_bloom_flares_and_depth_blur);

/* Uploads the projection, camera axes and position, and pixel scale and offset.
   Supply an s_frame_camera and an s_projection_storage. Replacement object cameras skip scaling.
   Only _view_mode_small gets special treatment, a fixed square at the origin without
   scaling or pixel bias. Some callers pass a render target as mode. */
void __fastcall render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode);

/* Sets the clip planes and builds a 16-value matrix from projection or, for null, the frame projection.
   Scaling multiplies the near plane and matrix by 0.15. Writes the matrix to output when supplied,
   otherwise uploads it when scaled changes. */
void __fastcall render_projection_set_constants(bool scaled, real const *projection, real *output);

/* Selects a drawing surface and sets its viewport, with a depth buffer if requested and available.
   Supply an e_render_target with a drawing surface. _render_target_current_frame and
   _render_target_exposure_sample supply none here. The viewport setup can read a null surface.
   level chooses a size of _render_target_shader_texture, 0 for the full one. The other targets ignore it. */
void __fastcall surface_select_with_viewport(short index, short level, bool use_depth);

/* Clears a 640 by 480 area of the current target to black, whatever the viewport is.
   The area starts at the upper left corner. The previous viewport is restored afterward. */
void __fastcall render_target_clear_full_screen(void);

/* Clears the channels, depth and stencil selected by flags. An empty selection does nothing.
   For a scaled frame with the frame buffer as its main target, first clears a 640 by 480
   area of the current target to black. */
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);

/* Sets the device's depth clip planes to the current near and far values, ignoring its arguments. */
void __stdcall render_depth_planes_apply(real near_depth, real far_depth);

/* Ends a depth layer and always returns true. It clears the queue's active layer flag.
   If a layer mode is set, it also restores the frame buffer and the full depth range.
   The mode itself stays set until depth_range_apply_parameters. */
bool __fastcall scene_restore_main_target(void);

/* Bitmap storage and texture stages */

/* Reuses the cached texture or asks the bitmap cache for it. Here and below, level_bias favors a
   smaller level of the texture, one unit for each halving of width and height. The flags control
   loading, waiting, full size and read priority. Returns null if no texture is available. */
D3DTexture *__fastcall fetch_bitmap_texture(s_bitmap_view *bitmap, dword flags, real level_bias);

/* Requests the bitmap's texture with a wait and returns it, a substitute or null.
   A shared texture or the resource loading countdown can cancel the wait. */
D3DTexture *__fastcall bitmap_get_texture_wait(s_bitmap_view *bitmap, real level_bias);

/* Requests the texture without asking to wait. The cache can force a wait.
   While the texture loads, the cache can supply another resident level or a shared texture.
   If a wait is still required and neither is available, it tries a placeholder.
   Returns null if no texture is available. */
D3DTexture *__fastcall bitmap_request_texture(s_bitmap_view *bitmap, real level_bias);

/* Requests the full-size texture, waits for it to load and returns it or null.
   A failed request does not fall back to a smaller image or a placeholder. */
D3DTexture *__fastcall bitmap_get_full_texture(s_bitmap_view *bitmap);

/* Waits for the full texture and returns its pixels and row pitch in bytes. If the texture is
   unavailable, returns null and leaves pitch alone. With wait clear the caller must avoid writing
   pixels still in use by the device. */
void *__fastcall bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch);

/* Builds a bitmap over the surface's pixels and returns true if the device format maps to an e_bitmap_format.
   On success the surface stays locked. Linear and unknown formats return false before the lock.
   In both cases the function first clears the bitmap and fills in its signature, dimensions and type. */
bool __stdcall bitmap_from_surface(D3DSurface *surface, byte *bitmap);

/* Sets the addressing and filters of a texture stage. mode is an e_texture_sampling_mode. */
void __fastcall texture_stage_set_sampling_mode(long stage, long mode);

/* Requests the bitmap's texture, records the result and the bitmap's dimensions and always returns true.
   It asks the cache to wait. The cache can supply a substitute or return null.
   A null bitmap leaves the stage alone. */
bool __fastcall texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real level_bias);

/* Requests a bitmap for a texture stage, records its size and returns true if found, even without a texture.
   NONE selects the first default bitmap or returns false if the default tag is NONE.
   An out-of-range index selects the first default bitmap and requires a valid default tag. */
bool __fastcall texture_stage_bind_tag_bitmap(long tag, short index, short stage, real level_bias);

/* Tries to bind the indexed bitmap. Only a failed first texture request returns true
   and leaves the stage unchanged. Success binds the second lookup, even if null.
   The index wraps at the bitmap count. NONE, a missing bitmap or a negative remainder
   leaves the stage unchanged and returns false. */
bool __fastcall texture_stage_try_tag_bitmap(long tag, short stage, short index);

/* Binds a bitmap of the requested type. Supply a nonnegative frame index.
   The index wraps at the bitmap count. A negative remainder would leave no bitmap
   for the type check.
   A missing tag, empty group or wrong type selects fallback_index in the default bitmap
   of that type, if available. */
void __fastcall texture_stage_bind_typed_bitmap(
	short stage, long bitmap_type, long tag, short fallback_index, short index, real level_bias);

/* Tries to bind a bitmap of the requested type. Supply a nonnegative index, which wraps at the bitmap count.
   Only a failed texture request before the type check returns true and leaves the stage unchanged.
   NONE, an empty group or a wrong type selects the default if available. A bind records the size even if the texture is null. */
bool __fastcall texture_stage_try_typed_bitmap(
	short stage, long tag, long bitmap_type, short fallback_index, short index);

/* Selects a render target as a texture and records the dimensions reported for the target, which can differ
   from the texture's. _render_target_frame_buffer and _render_target_current_frame both select the frame
   being drawn. */
void __fastcall texture_stage_bind_render_target(short stage, short index);

/* Sets the wanted texture of each of the four stages where it differs from the current one. */
void __fastcall texture_stages_apply();

/* Sets the wanted textures of all four stages, whether they changed or not. */
void __fastcall texture_stages_apply_all(void);

/* Unbinds the textures, index buffer and pixel shader and clears the pending texture bindings. */
void __fastcall render_device_unbind_resources(void);

/* Vertex programs and their inputs */

/* Returns the vertex program index for the requested mode. For geometry the mode is the vertex_kind of the
   section and variant_index its lightmapped_program or no_lightmap_program, by the type of the part.
   Modes 0, 1 and 2 return the mode number. Mode 3 returns variant_index + 2 if that index
   is in range, even for an empty entry. Otherwise it returns 0. */
long __fastcall vertex_shader_get_variant(long mode, dword variant_index, long tag);

/* Loads the program of a vertex shader tag that suits a mode and returns its input mask.
   Here and in the next two functions, each set bit identifies an input type the program needs.
   The bit number is the type's number in the vertex layout. The program's input list determines
   which device register receives it. */
dword __fastcall vertex_shader_select_variant(long mode, dword variant_index, long tag);

/* Loads one of the global vertex shaders in the variant for a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_global_variant(long mode, dword variant_index, long slot_index);

/* Loads one of the global vertex shaders and returns its input mask. */
dword __fastcall vertex_shader_select_global(long index);

/* Selects vertex program slot 0. NONE selects the built-in table.
   Only a tag or index change loads the program and clears the streams. */
void __fastcall vertex_shader_load(s_shader_cache *state, long tag, long index);

/* Clears all vertex streams and their layouts and marks them as changed. */
void __fastcall vertex_streams_reset(void *shader_cache);

/* Adds a stream with byte stride and offset. Layout points to a row of
   g_vertex_stream_descriptor_table. Observe the unchecked limit of 16 streams per draw. */
void __fastcall vertex_stream_add(s_shader_cache *state, long buffer, long stride, long offset, byte const *layout);

/* Adds the buffer at its byte offset with the layout selected by the stream's format. */
void __fastcall vertex_stream_add_buffer(s_stream_description const *stream);

/* Sends what changed in the vertex streams, input layouts and vertex program to the device.
   The next stream added is then stream zero of the next draw.
   Rebuilding the inputs can clear the layout change flag before the device calls.
   A layout change alone can therefore leave the device's stream bindings and program unchanged. */
void __stdcall vertex_shader_apply(void *shader_cache);

/* Applies the renderer's shader cache and starts the next draw at stream zero. */
void __fastcall vertex_shader_apply_current(void);

/* Clears the old streams and applies an e_vertex_layout for vertices sent one by one.
   Select a vertex program first. */
void __fastcall vertex_format_select_immediate(long layout);

/* Uploads the three rows of one transform to the vertex constants of the first node. */
void __fastcall vertex_constants_set_transform(real const *constants);

/* Sets scales and offsets to unpack compressed positions and texture coordinates.
   Supply minimum and maximum pairs for x, y, z, u and v. With null bounds or no compression
   flags, only a pending reset uploads unit scales and zero offsets. */
void __fastcall vertex_compression_set_constants(real const *bounds, long flags);

/* Uploads how deep the viewer is in planar fog, from 0 to 1, and both fog intensities.
   The depth is the negated distance to the fog plane divided by the fog depth.
   The divisor is at least 0.0001 and the result is clamped to [0, 1].
   With enabled clear, the intensity of planar fog is zero. */
void __fastcall fog_set_vertex_constants(bool enabled);

/* Loads a part's vertex program and sets its streams, returning true if they supply every input it needs.
   info is the s_geometry_part_summary of its section. part_type points to a word holding an e_geometry_part_type.
   Only vertex kind 3 uses the part type to select the variant.
   geometry_data is the s_draw_geometry that holds the part. The last three arguments are extra streams or null. */
bool __fastcall geometry_part_set_vertex_shader(
	long tag, byte const *info, word const *part_type, byte const *geometry_data,
	s_stream_description const *light_transfer, s_stream_description const *directions,
	s_stream_description const *colors);

/* Shader passes */

/* Resets the shader state and marks the default render states to be set again. */
void __fastcall shader_state_invalidate(void);

/* Sends the shader state's pixel program to the device and clears its changed mark. */
void __fastcall shader_state_apply_pixel_program(s_shader_pass_state *state);

/* Sends the shader state's changed vertex attribute values to the device. */
void __fastcall shader_state_apply_vertex_attributes(s_shader_pass_state *state);

/* Sends the shader state's changed vertex constants to the device. */
void __fastcall shader_state_apply_vertex_constants(s_shader_pass_state *state);

/* Fills the shader's texture stages from the material and engine textures named by the pass's bindings.
   The low nine bits of *range give the first index in texture_bindings.
   The upper seven bits give the number of bindings to read. */
void __fastcall shader_load_textures(s_shader_pass_state *state, word const *range);

/* Resets stale shader state and applies one material pass.
   Supply a valid material tag. A shader tag supplies four lighting settings.
   Other tag types and NONE clear those settings to zero. The pass still looks up the original tag.
   group selects a level of detail in the material's shader. stage selects its list of passes
   for an e_render_mode. pass_index selects a pass in that list. variant selects the pass's
   settings and program.
   Scale controls texture detail. Placed models and effects without a screen size use
   k_shader_scale_for_full_detail. */
void __fastcall shader_pass_set(long tag, long group, long stage, long pass_index, long variant, real scale);

/* Sets up shader passes for a target and returns true if it sets up at least one pass.
   It selects the requested pass or every pass for NONE. It skips variants without a vertex program.
   With fill_levels set, it draws a quad into each target level. Otherwise it only selects the target for drawing. */
bool __stdcall shader_draw_to_target(
	long tag, long stage, long wanted_pass, long variant, long target, bool fill_levels);

/* Runs up to two other shaders that supply textures to this material for the given stage. The target of the
   second has no levels to fill, so it stays as it is. The transparent stage can also take a copy of the screen. */
void __fastcall shader_update_render_textures(long tag, long stage);

/* Sets up the target and draw states and returns true when the caller should draw and call
   render_mode_end. A disabled pass still sets the stencil mode but returns false. */
bool __stdcall render_mode_begin_pass(long mode);

/* Sets up round ground shadows and returns true when the drawing states are ready.
   A bitmap request that yields no texture stops setup and returns false.
   A missing tag skips the bind and still allows setup. */
bool __fastcall simple_shadow_begin(void);

/* Disables the stencil and scissor tests and restores the main target and depth range. */
void __fastcall light_pass_end(void);

/* Visible geometry and transparent draws. A depth group collects parts of an object and its
   children that draw together for camouflage or an overlay. */

/* The transparent queue passes one group and its selection flags to overlay_object_render. */
struct s_overlay_draw_request
{
	long depth_group_index;
	long selection_mask;
};
CHECK_OFFSET(s_overlay_draw_request, selection_mask, 4);
CHECK_SIZE(s_overlay_draw_request, 8);

/* transparent_objects_render draws groups with disjoint screen bounds over one copy of the scene. */
struct s_merged_depth_groups
{
	byte count;
	byte indices[k_depth_group_limit];
};
CHECK_OFFSET(s_merged_depth_groups, indices, 1);
CHECK_SIZE(s_merged_depth_groups, 1 + k_depth_group_limit);

/* Queues marked geometry and the widgets attached to visible objects for the view or the current light.
   Only the view queues attached effects such as lens flares, sprite beams and liquids.
   layer_mode is an e_depth_layer_mode. */
void __fastcall render_queues_build(long layer_mode);

/* Queues the visible parts of marked entries in one depth group, each with its material. depth_group_index is
   k_no_depth_group for the entries outside any group. With group 0 the entries are the view's, otherwise those
   of the light being drawn. First-person entries go only into their own lists. */
void __stdcall visible_entries_queue_marked_parts(long group, dword selection_mask, long depth_group_index);

/* Returns true when it gets the part's material, sort position, sort depth bias, detail size scale
   and any sort plane.
   Missing geometry, a model without a selected section or a broken surface returns false. */
bool __fastcall visible_part_get_sort_info(
	short index, s_visible_part_sort_context *context, short part, short region_index);

/* The queue stores the projected diameter in steps of four pixels. */
#define k_pixels_per_screen_size_weight 4.0f

/* Applies the shader pass at the part's screen scale. part_range is the s_geometry_part_range. Shadow casters get
   a depth offset. */
void __fastcall visible_part_apply_shader(
	byte const *part_range, long stage, byte screen_size_weight, short entry_index, long shader_tag, long group,
	long pass, long variant);

/* Uploads the transform or the node transforms of a visible entry to the vertex constants. */
void __fastcall visible_entry_set_transform(s_render_transform_record const *record);

/* Sets opacity, depth scale and stencil as needed for a visible entry. If setup_water is true and the level
   section has water data, also uploads the ripple matrices and water constants. */
void __stdcall visible_entry_begin_draw(short index, long mode, bool setup_water);

/* Restores full opacity for translucent entries and normal depth for first-person foreground.
   In offscreen and lightmap passes, sky, transparent object and first-person draws select
   a stencil mode that writes zero. Ignores the lightmap palette request. */
void __fastcall visible_entry_end_draw(short index, long mode, bool unused_palette_requested);

#define k_stipple_opacity_tolerance 0.0001f

/* Returns the stipple pattern that selects which pixels to draw for the requested opacity.
   Opacity is clamped to 0 through 1 and rounded to the nearest sixteenth. */
dword *__fastcall stipple_pattern_for_opacity(real opacity);

/* Adds the current level section's sort planes to the table used to order transparent draws. */
void __fastcall transparent_planes_load(void);

/* Takes the next free item of the transparent queue, or null when all 1024 are used. */
s_transparent_queue_item *__fastcall transparent_queue_new_item(void);

/* Queues a transparent geometry draw and returns true if the queue has room.
   Copies size bytes from data and uses position for sorting. The caller must keep size at or
   below 36. Primitive and layout are an e_push_buffer_primitive and an e_vertex_layout.
   The optional begin and end callbacks each receive the copy of data.
   Between them, fill receives the destination, the byte count and the copy of data.
   It supplies count vertices at stride bytes each. The total must be a whole number
   of 32-bit words. At 2043 words or more the draw skips fill but still calls begin
   and end if supplied. A full queue returns false. */
bool __fastcall transparent_queue_add_geometry(
	long size, long begin, long fill, long end, long primitive, long layout, long stride, long count,
	void const *data, point3f const *position);

/* Sorts transparent items from first_draw_index on, calls each draw callback if present and restores full opacity.
   Lower types draw first. Within a type, an item across the first available sort plane from the camera
   draws before the plane. Without a plane, farther items draw first and flags break depth ties. */
void __fastcall transparent_queue_draw(void);

/* Draws and removes the items from first_draw_index on and always returns true.
   Earlier items stay in the queue. */
bool __fastcall transparent_queue_draw_and_empty(void);

/* Models and scenery */

/* Draws a whole model without an object from given node transforms, if its sections are loaded.
   Uses the passes of the transparent stage and only parts that take no light from a lightmap.
   When it sets the shader input context, it leaves that context pointing to a local variable
   that is no longer valid after the call. */
void __fastcall render_model_draw_with_nodes(long tag, transform4x3f const *nodes);

/* One value per distance class of ground detail, in near, middle and far order.
   The draw distance, fade scale and fade bias tables all use the same class index. */
typedef real t_placement_distance_table[3];

/* A placement packs x and y into ten bits each and z into the remaining twelve.
   Size, turn and each component of the ground direction use four bits apiece. */
#define k_placement_xy_mask 0x3ff
#define k_placement_y_shift 10
#define k_placement_z_shift 20
#define k_placement_four_bit_scale (1.0f / 15.0f)

/* Placement callbacks draw one batch. handle holds the visible cell, the batch and the distance class
   (PLACEMENT_HANDLE_CELL and its neighbors in placement_table.h). context is unused.
   The callbacks take the queue's s_sort_record as bytes. material_variant selects the pass variant.
   For the vertex program, quads use vertex_shader_variant, models use _vertex_shader_variant_mesh and flat shapes use 0. */

/* Draws the placed models one at a time, fading them with distance. */
void __stdcall placement_draw_models(
	long tag, long context, long group, long stage, long pass, dword handle, byte *sort_record);

/* Draws a batch of placed quads with the vertex program of their type. */
void __stdcall placement_draw_quads(
	long tag, long context, long group, long stage, long pass, dword handle, byte *sort_record);

/* Draws a batch of _placement_quads_second, the same way as _placement_quads. */
void __stdcall placement_draw_second_quads(
	long tag, long context, long group, long stage, long pass, dword handle, byte *sort_record);

/* Draws placed triangles or quads just above the surface. */
void __stdcall placement_draw_flat_shapes(
	long tag, long context, long group, long stage, long pass, dword handle, byte *sort_record);

/* Sprites, beams and weather */

/* Draws a rotated sprite centered on point. Width and height are half sizes in world units.
   Skips the draw if either is nonpositive or the point cannot be projected. */
void __stdcall sprite_draw(point3f const *point, real half_width, real half_height, real cosine, real sine, dword color);

/* Tries to draw one sprite per point or segment. True means the bitmap check passes,
   even if nothing shows. A failed first texture request returns false. NONE selects
   the round spot, which can be missing without failing the check. Supply at most 256 sprites.
   Points use the supplied cosine and sine. Segments follow their projected direction when
   projection succeeds and use zero rotation otherwise. They have zero size if either end
   is behind the camera, at zero depth or off axis by at least twice its depth horizontally
   or vertically. Perspective puts the midpoint halfway across the projection.
   The depth ramp maps scene depth to a fade factor from 0 to 1 across the sprite's depth range.
   With fades_at_scene set, sprites fade where they meet the scene. They draw only when the ramp changes their depth. */
bool __stdcall sprite_strip_draw(
	long tag, s_sprite_strip_point const *points, long count, long bitmap_index, real cosine, real sine,
	bool segments, bool perspective, bool fades_at_scene);

/* Queues a light beam if the transparent queue has room. The callback tries to draw a row of glowing sprites
   per nonempty group unless the tag is NONE or the opacity after fading is zero or less.
   Supply at most 256 points per group. */
void __fastcall light_beam_queue_draw(
	long object_index, long tag_index, point3f const *position, vector3f const *direction, vector3f const *up,
	real scale, real opacity, vector3f const *color);

/* Queues liquid for sorted drawing if the queue has room. A null endpoint uses the start position.
   Opacity from 0 to 1 is stored as a byte. */
void __fastcall liquid_queue_draw(
	byte is_weapon_view, long object_index, long tag_index, long liquid_index, point3f const *position,
	point3f const *endpoint, vector3f const *forward, vector3f const *up, real opacity);

/* Sets the bitmap, blend mode, transform and pixel shader for a contrail ribbon. tag and bitmap_index give the bitmap.
   shader is an s_contrail_shader with the other settings. The function does nothing unless its mode is 1. */
void __fastcall contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags);

/* Tries to draw three moving weather textures over the view and always returns true.
   context is an s_weather_layers. Its entry for the view being drawn (g_frame_storage.index) supplies the offsets, sizes
   and strengths of the layers. The bitmaps, the depth range, the color and the scale of the offsets are the same for all
   views. An unusable depth range skips the draw. */
bool __stdcall weather_layer_draw(void *context);

/* Screen effects */

/* Tests the visibility of the view's lens flares without writing color or depth.
   The unused frame modes set up the device but skip the tests. */
void __fastcall lens_flares_test_visibility();

/* Draws a screen effect on the supplied grid. The first two weights select the shader variant.
   Saves all four weights even when a tag of NONE, an empty view or a target other than the
   frame buffer skips the draw. */
void __fastcall screen_effect_draw(
	long tag, real const *weights, long columns, long rows, s_filter_vector const *grid);

/* Draws the requested bloom, the scenario's screen effects and the requested lens flares over the picture.
   It first resets the view's exposure if available.
   Bloom needs positive base strength. Scenario effects need a nonzero weight, a supported
   frame mode and an unscaled full-screen view outside depth layers. */
void __stdcall screen_effects_draw(bool show_lens_flares, bool draw_bloom);

/* Fades a saved copy of the screen over the frame. It updates timed effects first.
   Only a positive fade strength allows capture and drawing.
   It captures the screen before drawing if requested. An unavailable capture target resets timed effects
   on a capture request. */
void __fastcall saved_screen_fade_draw(void);

/* Covers the view with a color in one of the blend modes of e_screen_flash_blend, for a screen flash. */
void __fastcall screen_flash_draw(void);

/* Immediate drawing, interface quads and text */

enum { k_draw_opaque = 1 };

/* Sets the states to draw untextured shapes in the world with vertex colors, opaque or blended (0). */
void __stdcall immediate_draw_begin_world(long opaque);

/* Sets the states to draw untextured shapes in screen coordinates with vertex colors. */
void __fastcall immediate_draw_begin_screen();

/* Sets the states to draw blended rectangles of one color in screen coordinates. */
void __fastcall solid_rectangle_begin();

/* Fills a screen rectangle with one color using the states set by solid_rectangle_begin. */
void __fastcall solid_rectangle_draw(short_rectangle2d const *rectangle, color4f const *color);

/* Sets screen quad constants and up to three bitmaps, stopping at the first missing one.
   The preserve field of s_interface_quad_request skips shader reset, render state and pixel shader setup.
   Even outside the screen view, the function interrupts active immediate drawing regardless of preserve.
   It resets shader state unless preserve is set. */
void __stdcall interface_quad_set_material(void *material);

/* Draws a quad from four corners, each an s_interface_quad_vertex with position, texture coordinates and color.
   Does nothing outside the screen view. */
void __stdcall interface_quad_draw_corners(void *vertices);

/* Draws a screen quad with up to three bitmaps. request is an s_interface_quad_request and vertices are four
   s_interface_quad_vertex. Does nothing outside the screen view. */
void __stdcall interface_quad_draw(void const *request, void const *vertices);

/* Expands escapes and draws the string in the screen view. A nonzero color points to a color3f.
   The style supplies the shadow. The shadow argument only reaches a field of the quad request that nothing reads.
   Null bounds select the safe area. Optional clip points to a short_rectangle2d.
   Optional position points to two writable shorts for the final x coordinate and baseline. */
void __fastcall text_draw_string(
	short_rectangle2d const *bounds, word const *string, void const *clip, void const *position,
	long line_gap, real scale, long color, void const *shadow);

/* Draws a string in its bounds with the current text color and the default scale. */
void __fastcall text_draw_string_in_bounds(short_rectangle2d *bounds, word const *text);

/* Text drawing with the caller's pixel shader */

/* Draws scaled text without the usual render state and pixel shader setup for the font.
   Drawing still interrupts immediate drawing, sets the font texture and its sampling states,
   and selects the built-in vertex program.
   The text itself is the object to match the original's calling convention. */
class c_text_string
{
public:
	void text_draw_string_keep_states(short_rectangle2d const *bounds, real scale) const;
};

#endif
