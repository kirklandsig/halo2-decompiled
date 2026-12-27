/* The renderer draws views into the frame buffer or a texture. This interface covers device setup,
   shader passes, drawing queues, screen effects, interface quads and text.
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

/* A layout number followed by pairs of vertex attributes and formats. */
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
struct s_render_reset_state;
struct s_shader_cache;
struct s_transparent_queue_item;
struct s_stream_description;
union point3f;
struct s_render_transform_record;
union vector3f;
struct s_vertex_buffer_view;
struct D3DSurface;
struct s_render_device_settings;
struct s_filter_vector;
struct transform4x3f;
struct s_render_frame_parameters;
struct s_sprite_strip_point;
struct s_saved_frame_view;
struct s_transparent_queue_state;
struct s_visible_part_sort_context;

extern byte g_light_shader_rendering;
extern real g_render_viewport_scale; /* Clamped to 1/16 through 1 for a scaled view. */
extern s_transparent_queue_state g_transparent_queue;
extern byte const g_vertex_stream_descriptor_table[k_vertex_layout_count][k_vertex_layout_bytes];
extern byte g_render_shader_state_dirty;
extern byte g_sprite_render_state_dirty;
extern real g_fog_gamma_weight; /* Positive weights blend toward fog gamma, up to full weight at 1. */
extern real g_fog_gamma;
extern byte g_object_shadows_rendering;
extern void *g_render_device;

/* Device and frame buffers */

/* Creates the device, palettes, targets, font bitmap and caches once. Sets the default render
   and texture states and prepares visibility tests and bloom. */
void render_device_initialize();

/* Creates or resets the device and returns whether it exists, even if a reset failed.
   An invalid interval is stored as 1 but sent to the device as 0. Invalid filter levels select 3. */
bool __fastcall render_device_configure(s_render_device_settings const *settings);

/* Shows one blank frame and returns true if it creates the temporary device.
   It reads the video settings before creation and releases the device after the swap.
   Creation failure returns false. */
__declspec(noinline) bool render_device_show_blank_frame();

/* Releases the frame buffers, small targets, placeholder textures, transparent queue, font bitmap,
   caches and device. If the timed effects exist, it clears them and marks the allocated screen
   copy for release unless its release is already pending. */
void render_device_dispose();

/* Gets both back buffers and the depth buffer and returns true if all required surfaces and textures exist.
   It makes textures that read from the buffers. Allocation failures set the result to false.
   The first back buffer and the depth surface must exist. The depth setup still reads them
   after a failed surface check. */
bool __fastcall frame_buffers_create();

/* Releases the back buffers and the depth buffer and frees the textures made on them. */
void __fastcall frame_buffers_release(void);

/* Resets timed screen effects, bloom settings, cached glyphs and visibility tests for a new map. */
void render_map_begin();

/* Invalidates cached glyph entries and forgets the map's global rendering data. */
void render_map_end();

/* Creates the pool that keeps each object's lighting from frame to frame. */
void __fastcall object_render_state_pool_create(void);

/* Starts the frame and updates the caches and gamma ramp.
   A positive fog weight blends the ramp toward the fog setting when the stored view
   covers 640 by 480 pixels at the origin and there is at most one player view. */
void __fastcall frame_apply_parameters(s_render_frame_parameters const *parameters);

/* Draws the overlay and presents the frame. A nonzero bitmap_address requests a copy into
   a 32-bit bitmap without mipmaps before the overlay is drawn. A nonzero low byte of
   read_depth_buffer selects the depth buffer for the copy. */
void __fastcall back_buffer_swap(long bitmap_address, long read_depth_buffer);

/* Counts a vertical blank, the interval between screen refreshes. When the swap count in
   vblank_data changes, returns the number of blanks since the last change. Otherwise returns zero. */
long __fastcall render_device_count_vblanks(void const *vblank_data);

/* Saves the overlay bounds, pixel address and brightness for each buffer swap.
   Keep the pixels valid until the address is replaced or the overlay is disabled.
   Each grayscale value is multiplied by brightness_scale and clamped to 0 through 255
   at draw time. A zero address disables the overlay. */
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

/* Uploads the projection, camera axes and position, and the scale and offset to pixels.
   Only _view_mode_small gets special handling. Some callers pass a render target as mode. */
void __fastcall render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode);

/* Sets the clip planes and builds a 16-value matrix from projection or, for null, the frame projection.
   Scaling multiplies the near plane and matrix by 0.15. Writes the matrix to output when supplied,
   otherwise uploads it when scaled changes. */
void __fastcall render_projection_set_constants(bool scaled, real const *projection, real *output);

/* Selects a drawing surface and sets its viewport, with a depth buffer if requested and available.
   Supply an e_render_target with a drawing surface. _render_target_previous_frame and
   _render_target_exposure_sample supply none here. The viewport setup can read a null surface.
   element selects a level of _render_target_shader_texture. */
void __fastcall surface_select_with_viewport(short index, short element, bool use_depth);

/* Clears a 640 by 480 area of the current target to black, whatever the viewport is.
   The area starts at the upper left corner. The previous viewport is restored afterward. */
void __fastcall render_target_clear_full_screen(void);

/* Clears the channels, depth and stencil selected by flags.
   If the frame is scaled and its main target is the frame buffer, the renderer first
   clears a 640 by 480 area of the current target to black. */
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);

/* Sets the device's depth clip planes to the current near and far values, ignoring its arguments. */
void __stdcall render_depth_planes_apply(real near_depth, real far_depth);

/* Ends depth layering and always returns true.
   Restores the frame buffer and full depth range if a layer mode is set. */
bool __fastcall scene_restore_main_target(void);

/* Bitmap storage and texture stages */

/* Reuses the cached texture or asks the bitmap cache for it. Here and below, level_bias favors a
   smaller level of the texture, one unit for each halving of width and height. The flags control
   loading, waiting, full size and read priority. Returns null if no texture is available. */
D3DTexture *__fastcall fetch_bitmap_texture(s_bitmap_view *bitmap, dword flags, real level_bias);

/* Requests the bitmap's texture and asks the cache to wait for it if it needs loading.
   The cache can return a substitute. */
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

/* Requests a bitmap for a stage and returns true if it finds the bitmap, even without a texture.
   It records the bitmap's dimensions. A tag of NONE or an out-of-range index selects the first
   bitmap of the default tag. */
bool __fastcall texture_stage_bind_tag_bitmap(long tag, short index, short stage, real level_bias);

/* Tries to bind the indexed bitmap and returns true only if the request yields no texture.
   A nonnegative index wraps at the bitmap count. A negative remainder gives no bitmap.
   A missing tag or bitmap leaves the stage unchanged and returns false. */
bool __fastcall texture_stage_try_tag_bitmap(long tag, short stage, short index);

/* Binds a bitmap of the requested type. Supply a nonnegative frame index.
   The index wraps at the bitmap count. A negative remainder would leave no bitmap
   for the type check.
   A missing tag, empty group or wrong type selects fallback_index in the default bitmap
   of that type, if available. */
void __fastcall texture_stage_bind_typed_bitmap(
	short stage, long bitmap_type, long tag, short fallback_index, short index, real level_bias);

/* Tries to bind a bitmap of the requested type and returns true only if the texture request
   yields no texture. In that case the stage stays unchanged.
   Supply a nonnegative frame index. The index wraps at the bitmap count.
   A negative remainder would leave no bitmap for the texture request.
   The request comes before the type check.
   Otherwise binds the bitmap or the default for that type if available, records its size
   when bound and returns false. */
bool __fastcall texture_stage_try_typed_bitmap(
	short stage, long tag, long bitmap_type, short fallback_index, short index);

/* Selects a render target as a texture and records the dimensions reported for the target, which can differ
   from the texture's. The frame buffer and _render_target_previous_frame both stand for the picture of the
   previous frame. */
void __fastcall texture_stage_bind_render_target(short stage, short index);

/* Sets the wanted texture of each of the four stages where it differs from the current one. */
void __fastcall texture_stages_apply();

/* Sets the wanted textures of all four stages, whether they changed or not. */
void __fastcall texture_stages_apply_all(void);

/* Unbinds the textures, index buffer and pixel shader and clears the pending texture bindings. */
void __fastcall render_device_unbind_resources(void);

/* Vertex programs and their inputs */

/* Returns the vertex program index for the requested mode. For geometry the mode is the vertex_kind of the
   section and index its lightmapped_program or no_lightmap_program, by the type of the part.
   Modes 0, 1 and 2 return the mode number. Mode 3 returns index + 2 if the tag has
   that program and falls back to program 0 otherwise. */
long __fastcall vertex_shader_get_variant(long mode, dword index, long tag);

/* Loads the program of a vertex shader tag that suits a mode and returns its input mask.
   Here and in the next two functions, each set bit identifies an input type the program needs.
   The bit number is the type's number in the vertex layout. The program's input list determines
   which device register receives it. */
dword __fastcall vertex_shader_select_variant(long mode, dword index, long tag);

/* Loads one of the global vertex shaders in the variant for a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_global_variant(long mode, dword index, long slot_index);

/* Loads one of the global vertex shaders and returns its input mask. */
dword __fastcall vertex_shader_select_global(long index);

/* Loads a vertex program into slot 0. Only a change of tag or program index clears the old streams. */
void __fastcall vertex_shader_load(s_shader_cache *state, long tag, long index);

/* Clears all vertex streams and their layouts and marks them as changed. */
void __fastcall vertex_streams_reset(void *shader_cache);

/* Adds a stream to the shader cache. Stride and offset are in bytes. Layout points to a row
   of g_vertex_stream_descriptor_table. */
void __fastcall vertex_stream_add(s_shader_cache *state, long buffer, long stride, long offset, byte const *layout);

/* Adds the buffer at its byte offset with the layout selected by the stream's format. */
void __fastcall vertex_stream_add_buffer(s_stream_description const *stream);

/* Applies the vertex shader cache and starts the next draw at stream zero.
   Rebuilding the inputs can clear the layout change flag before the device calls.
   A layout change alone can therefore leave the device's stream bindings and program unchanged. */
void __stdcall vertex_shader_apply(void *shader_cache);

/* Applies the renderer's shader cache and starts the next draw at stream zero. */
void __fastcall vertex_shader_apply_current(void);

/* Sets the layout (e_vertex_layout) for vertices that are sent one by one, and applies it. */
void __fastcall vertex_format_select_immediate(long layout);

/* Uploads the three rows of one transform to the vertex constants of the first node. */
void __fastcall vertex_constants_set_transform(real const *constants);

/* Uploads the scales and offsets that unpack compressed positions and texture coordinates. The bounds are
   pairs of lowest and highest values for x, y, z, u and v. */
void __fastcall vertex_compression_set_constants(real const *bounds, long flags);

/* Uploads the negated distance to the fog plane as a fraction of fog depth clamped to [0, 1].
   Also uploads both fog intensities, suppressing planar fog when disabled. */
void __fastcall fog_set_vertex_constants(bool enabled);

/* Loads a part's vertex program and sets its streams, returning true if they supply every input it needs.
   info is the s_geometry_part_summary of its section. kind gives the part type that selects the variant.
   definition is the s_draw_geometry that holds the part. The last three arguments are extra streams or null. */
bool __fastcall geometry_part_set_vertex_shader(
	long tag, byte const *info, word const *kind, byte const *definition,
	s_vertex_buffer_view const *light_transfer, s_vertex_buffer_view const *directions,
	s_vertex_buffer_view const *colors);

/* Shader passes */

/* Resets the shader state and marks the default render states to be set again. */
void __fastcall shader_state_invalidate(void);

/* Sends the shader state's pixel program to the device and clears its changed mark. */
void __fastcall shader_state_apply_pixel_program(s_render_reset_state *state);

/* Sends the shader state's changed vertex attribute values to the device. */
void __fastcall shader_state_apply_vertex_attributes(s_render_reset_state *state);

/* Sends the shader state's changed vertex constants to the device. */
void __fastcall shader_state_apply_vertex_constants(s_render_reset_state *state);

/* Fills the shader's texture stages from the material and engine textures named by the pass's bindings.
   The low nine bits of *range give the first index in texture_bindings.
   The upper seven bits give the number of bindings to read. */
void __fastcall shader_load_textures(s_render_reset_state *state, word const *range);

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

/* Returns true when it gets the part's material, sort position, detail size scale and any sort plane.
   Missing geometry, a model without a selected section or a broken surface returns false. */
bool __fastcall visible_part_get_sort_info(
	short index, s_visible_part_sort_context *context, short part, short region_index);

/* The queue stores the projected diameter in steps of four pixels. */
#define k_pixels_per_screen_size_weight 4.0f

/* Applies the shader pass at the part's screen scale. source is the s_geometry_part_range. Shadow casters get
   a depth offset. */
void __fastcall visible_part_apply_shader(
	byte const *source, long stage, byte screen_size_weight, short entry_index, long shader_tag, long group,
	long pass, long variant);

/* Uploads the transform or the node transforms of a visible entry to the vertex constants. */
void __fastcall visible_entry_set_transform(s_render_transform_record const *record);

/* Sets opacity, depth scale and stencil as needed for a visible entry. If setup is true and the level
   section has water data, also uploads the ripple matrices and water constants. */
void __stdcall visible_entry_begin_draw(short index, long mode, bool setup);

/* Restores opacity, depth scale and stencil after drawing a visible entry.
   Ignores the flag that says whether the caller requested a lightmap palette. */
void __fastcall visible_entry_end_draw(short index, long mode, bool unused_palette_requested);

#define k_stipple_opacity_tolerance 0.0001f

/* Returns a stipple mask that selects which pixels to draw for the requested opacity.
   Opacity is clamped to 0 through 1 and rounded to the nearest sixteenth. */
dword *__fastcall opacity_mask_for_value(real opacity);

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

/* Sorts and draws the transparent items from first_draw_index on, then restores full opacity.
   Lower types draw first. Within a type, an item across a sort plane from the camera draws
   before the plane. Without a plane, farther items draw first and flags break depth ties.
   Each item's callback draws it if present. */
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

/* The placement callbacks receive the queue's s_sort_record as bytes.
   material_variant selects the pass variant and vertex_shader_variant selects its vertex program. */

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

/* Tries to draw one sprite per point or segment and returns true if the bitmap check allows drawing.
   A request that yields no texture returns false. True does not guarantee that any sprite is visible.
   Point sprites use the supplied cosine and sine. Segment sprites follow the projected segment
   when projection succeeds. The caller must keep the sprite count at or below 256.
   With perspective set, segment midpoints are halfway between the projected endpoints.
   A tag of NONE selects the round spot.
   The depth ramp maps the sprite's depth range to a value from 0 to 1 for comparison with the scene.
   Filtered sprites draw only when the ramp changes their depth. */
bool __stdcall sprite_strip_draw(
	long tag, s_sprite_strip_point const *points, long count, long bitmap_index, real cosine, real sine,
	bool segments, bool perspective, bool filtered);

/* Queues a light beam if the transparent queue has room.
   The draw callback builds a row of glowing sprites for each nonempty group in the beam. */
void __fastcall light_beam_queue_draw(
	long object_index, long tag_index, point3f const *position, vector3f const *direction, vector3f const *up,
	real scale, real opacity, vector3f const *color);

/* Queues liquid for sorted drawing if the queue has room. A null endpoint uses the start position.
   Opacity from 0 to 1 is stored as a byte. */
void __fastcall liquid_queue_draw(
	byte is_weapon_view, long object_index, long tag_index, long liquid_index, point3f const *position,
	point3f const *endpoint, vector3f const *forward, vector3f const *up, real opacity);

/* Sets the bitmap, blend mode, transform and pixel shader for a contrail ribbon in mode 1.
   Other modes do nothing. */
void __fastcall contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags);

/* Tries to draw the weather layer in context over the view and always returns true.
   It uses three moving textures within the layer's depth range.
   An unusable depth range skips the draw. */
bool __stdcall weather_layer_draw(void *context);

/* Screen effects */

/* Draws the visibility tests of the view's lens flares, without writing color or depth. */
void __fastcall lens_flares_test_visibility();

/* Draws a screen effect on the supplied grid. The first two weights select the shader variant.
   Saves all four weights even when a tag of NONE, an empty view or a target other than the
   frame buffer skips the draw. */
void __fastcall screen_effect_draw(
	long tag, real const *weights, long columns, long rows, s_filter_vector const *grid);

/* Resets exposure when available, draws optional bloom, applies the scenario's screen effects
   and finally adds lens flares if requested. */
void __stdcall screen_effects_draw(bool show_lens_flares, bool draw_bloom);

/* Takes a copy of the screen when asked and blends the copy over the new frame while it fades. */
void __fastcall saved_screen_fade_draw(void);

/* Covers the view with a color in one of the blend modes of e_screen_flash_blend, for a screen flash. */
void __fastcall screen_flash_draw(void);

/* Immediate drawing, interface quads and text */

/* Sets the states to draw untextured shapes in the world with vertex colors, opaque or blended. */
void __stdcall immediate_draw_begin_world(long opaque);

/* Sets the states to draw untextured shapes in screen coordinates with vertex colors. */
void __fastcall immediate_draw_begin_screen();

/* Sets the states to draw blended rectangles of one color in screen coordinates. */
void __fastcall solid_rectangle_begin();

/* Fills a screen rectangle with one color using the states set by solid_rectangle_begin. */
void __fastcall solid_rectangle_draw(short_rectangle2d const *rectangle, color4f const *color);

/* Sets constants and up to three bitmaps for screen quads. material is an s_interface_quad_request. Its preserve
   field skips the usual render state and pixel shader setup. */
void __stdcall interface_quad_set_material(void *material);

/* Draws a quad from four corners, each an s_interface_quad_vertex with position, texture coordinates and color.
   Does nothing outside the screen view. */
void __stdcall interface_quad_draw_corners(void *vertices);

/* Draws a screen quad with up to three bitmaps. request is an s_interface_quad_request and vertices are four
   s_interface_quad_vertex. Does nothing outside the screen view. */
void __stdcall interface_quad_draw(void const *request, void const *vertices);

/* Expands escapes and draws the string in the screen view. A nonzero color is the address of
   a color3f tint. The text style supplies the shadow. If supplied, position must point to two
   writable shorts for the final x coordinate and baseline. */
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
