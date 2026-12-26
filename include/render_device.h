/* The core of the renderer: the graphics device and its frame buffers, vertex programs, texture stages and
   render targets, and the queue of transparent items that are drawn from back to front. */

#ifndef RENDER_DEVICE_H
#define RENDER_DEVICE_H

#include "base_definitions.h"
#include <xtl.h>

struct short_rectangle2d;
struct short_rectangle2d;
struct color4f;
struct s_bitmap_view;
struct s_bitmap_element;
struct s_render_reset_state;
struct s_network_session_state_view;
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

/* Sets up round ground shadows unless the bitmap request is still pending. A missing tag skips the bind
   but still allows setup. */
bool __fastcall simple_shadow_begin(void);

/* How a texture is read: what lies outside it, and whether its texels are smoothed and smaller levels used.
   The last three do the same as the ones that they are named after. */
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

/* Sets the addressing and filters of a texture stage. mode is an e_texture_sampling_mode. */
void __fastcall texture_stage_set_sampling_mode(long stage, long mode);

/* The overlay scales each grayscale pixel by brightness_scale and clamps it to the range 0 to 255. */
void __fastcall screen_overlay_set_image(short_rectangle2d const *bounds, long pixels, long brightness_scale);

/* Draws a quad from four corners with position, texture coordinates and color. */
void __stdcall interface_quad_draw_corners(void *vertices);

void __fastcall solid_rectangle_draw(short_rectangle2d const *rectangle, color4f const *color);

/* Releases the back buffers and the depth buffer and frees the textures made on them. */
void __fastcall frame_buffers_release(void);

D3DTexture *__fastcall fetch_bitmap_texture(s_bitmap_view *bitmap, dword flags, real priority);

/* Gets the bitmap's texture, loading it and waiting for it when it is not in the cache. */
D3DTexture *__fastcall bitmap_get_texture_wait(s_bitmap_view *bitmap, real priority);

/* Gets the bitmap's texture if it is in the cache, else asks for it without waiting. */
D3DTexture *__fastcall bitmap_request_texture(s_bitmap_view *bitmap, real priority);

/* Gets the bitmap's texture in its full size, waiting for it to load. */
D3DTexture *__fastcall bitmap_get_full_texture(s_bitmap_view *bitmap);

/* Loads a bitmap's texture and makes it the one wanted in a texture stage, with its size. */
bool __fastcall texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);

/* Binds the indexed bitmap if ready, wrapping the index by the bitmap count. Returns true only if the
   request yields no texture. A missing tag or bitmap leaves the stage unchanged and returns false. */
bool __fastcall texture_stage_try_tag_bitmap(long tag, short stage, short index);

/* Binds a bitmap of the requested type or its default if the tag has none. */
void __fastcall texture_stage_bind_typed_bitmap(
	short stage, long bitmap_type, long tag, short fallback_index, short index, real priority);

/* Binds a bitmap and records its size. A missing tag, empty group or wrong type selects the default for
   that type. A pending request leaves the stage unchanged and returns true. */
bool __fastcall texture_stage_try_typed_bitmap(
	short stage, long tag, long bitmap_type, short fallback_index, short index);

/* Gets the address and the row pitch of a bitmap's texture so that its pixels can be written. Without wait
   the caller must know that the device does not read those pixels. */
void *__fastcall bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch);

/* Puts a bitmap of a tag into a texture stage, or the default bitmap when it has no such one. */
bool __fastcall texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority);

/* Makes a render target the current one, with or without its depth buffer, and sets the viewport. */
void __fastcall surface_select_with_viewport(short index, short element, bool use_depth);

/* Selects a render target as a texture and records its dimensions. The frame buffer stands for the picture of
   the previous frame. */
void __fastcall texture_stage_bind_render_target(short stage, short index);

/* Gets the stipple pattern for an opacity from 0 to 1. */
dword *__fastcall opacity_mask_for_value(real value);

/* Sends the shader state's pixel program to the device and clears its changed mark. */
void __fastcall shader_state_apply_pixel_program(s_render_reset_state *state);

/* Uploads the three rows of one transform to the vertex constants of the first node. */
void __fastcall vertex_constants_set_transform(real const *constants);

/* Sets the wanted texture of each of the four stages where it differs from the current one. */
void __fastcall texture_stages_apply();

/* Sets the wanted textures of all four stages, whether they changed or not. */
void __fastcall texture_stages_apply_all(void);

/* Gets the session that the current network mode works on; false if there is none in use. */
bool __fastcall network_session_manager_get_active(s_network_session_state_view **out);

/* Modes 0, 1 and 2 select the program with the same index. Mode 3 selects index + 2 if the tag has that
   program and falls back to program 0 otherwise. */
long __fastcall vertex_shader_get_variant(long mode, dword index, long tag);

/* Sends the changed streams, inputs and vertex program to the device. The streams of the next draw are
   then added from the first one again. */
void __stdcall vertex_shader_apply(void *memory);

/* Clears all vertex streams and their layouts and marks them as changed. */
void __fastcall vertex_streams_reset(void *memory);

/* Loads a vertex program into slot 0. Only a change of tag or program index clears the old streams. */
void __fastcall vertex_shader_load(s_shader_cache *state, long tag, long index);

/* Adds the next vertex stream with its layout, and marks what changed. */
void __fastcall vertex_stream_add(s_shader_cache *state, long buffer, long stride, long offset, byte const *layout);

/* Loads the program of a vertex shader tag that suits a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_variant(long mode, dword index, long tag);

/* Loads one of the global vertex shaders in the variant for a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_global_variant(long mode, dword index, long slot_index);

/* Loads one of the global vertex shaders and returns its input mask. */
dword __fastcall vertex_shader_select_global(long index);

/* Takes the next free item of the transparent queue, or null when all 1024 are used. */
s_transparent_queue_item *__fastcall transparent_queue_new_item(void);

enum
{
	k_compressed_positions_flag = 1,
	k_compressed_texture_coordinates_flag = 2,
};

/* Uploads the scales and offsets that unpack compressed positions and texture coordinates. The bounds are
   pairs of lowest and highest values for x, y, z, u and v. */
void __fastcall vertex_compression_set_constants(real const *bounds, long flags);

void __fastcall vertex_stream_add_buffer(s_stream_description const *stream);

/* Unbinds the textures, index buffer and pixel shader and clears the pending texture bindings. */
void __fastcall render_device_unbind_resources(void);

/* Takes a copy of the screen when asked and blends the copy over the new frame while it fades. */
void __fastcall saved_screen_fade_draw(void);

/* Clears the color of the whole 640 by 480 screen to black, whatever the viewport is. */
void __fastcall render_target_clear_full_screen(void);

/* Clears the chosen parts of the current target. */
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);

/* Sets the device's depth clip planes to the current near and far values, ignoring its arguments. */
void __stdcall render_depth_planes_apply(real x, real y);

/* Marks the depth layer inactive. If a depth layer mode is set, restores the frame buffer as the main target
   and the full depth range. */
bool __fastcall scene_restore_main_target(void);

/* Ends the drawing of a light or shadow: stencil and scissors off, main target and depth range back. */
void __fastcall light_pass_end(void);

/* Resets the shader state and marks the default render states to be set again. */
void __fastcall shader_state_invalidate(void);

/* Sends the shader state's changed vertex attribute values to the device. */
void __fastcall shader_state_apply_vertex_attributes(s_render_reset_state *state);

/* Sends the shader state's changed vertex constants to the device. */
void __fastcall shader_state_apply_vertex_constants(s_render_reset_state *state);

void __fastcall object_render_state_pool_create(void);

/* Adds the current level section's sort planes to the table used to order transparent draws. */
void __fastcall transparent_planes_load(void);

/* Sorts the transparent items from back to front, draws each one with its callback and sets the opacity
   back. */
void __fastcall transparent_queue_draw(void);

/* Queues a draw for transparent_item_draw_geometry. begin, fill and end are callbacks, primitive is an
   e_push_buffer_primitive and layout the number of a vertex layout. */
bool __fastcall transparent_queue_add_geometry(
	long size, long begin, long fill, long end, long primitive, long layout, long stride, long count,
	void const *data, point3f const *position);

/* The primitives that push_buffer_draw_vertices can draw */
enum e_push_buffer_primitive
{
	_push_buffer_points = 0,
	_push_buffer_lines = 1,
	_push_buffer_triangles = 2,
	_push_buffer_quads = 3,
	_push_buffer_triangle_strip = 4,
};

/* Uploads the transform or the node transforms of a visible entry to the vertex constants. */
void __fastcall visible_entry_set_transform(s_render_transform_record const *record);

/* Uploads the fog values for the vertex programs: the negated distance to the fog plane as a part of the
   planar fog's depth, from 0 to 1, and the intensities of the two fogs, that of the planar fog only
   when enabled. */
void __fastcall fog_set_vertex_constants(bool enabled);

void __fastcall vertex_shader_apply_current(void);

/* Sets the layout (e_vertex_layout) for vertices that are sent one by one, and applies it. */
void __fastcall vertex_format_select_immediate(long layout);

/* Draws the transparent queue and drops the items that were drawn. */
bool __fastcall transparent_queue_draw_and_empty(void);

/* Queues a row of glowing sprites along the beam for sorted drawing. */
void __fastcall light_beam_queue_draw(
	long object_index, long tag_index, point3f const *position, vector3f const *direction, vector3f const *up, real scale,
	real opacity, vector3f const *color);

/* Queues a liquid effect, which liquid_draw draws, for sorted drawing. Without an endpoint it ends where
   it starts. The opacity from 0 to 1 is kept as a byte. */
void __fastcall liquid_queue_draw(
	byte is_weapon_view, long object_index, long tag_index, long liquid_index, point3f const *position,
	point3f const *endpoint, vector3f const *forward, vector3f const *up, real opacity);

/* Loads the variant of a vertex program that suits a part and sets the part's vertex streams. info is the
   s_geometry_part_summary of its section. Returns true if the streams supply all the inputs that the program
   needs. */
bool __fastcall geometry_part_set_vertex_shader(
	long tag, byte const *info, word const *kind, byte const *definition,
	s_vertex_buffer_view const *third, s_vertex_buffer_view const *second,
	s_vertex_buffer_view const *first);

/* Fills in a bitmap that describes a device surface and its pixels; false for an unknown format. */
bool __stdcall bitmap_from_surface(D3DSurface *surface, byte *bitmap);

/* Stores the display settings and creates the device with them, or resets the one there is. */
bool __fastcall render_device_configure(s_render_device_settings const *settings);

/* Sets the states to draw untextured shapes in the world with vertex colors, opaque or blended. */
void __stdcall immediate_draw_begin_world(long opaque);

/* Computes the view projection matrix, shrunk to 0.15 when scaled so that what is drawn counts as nearer.
   Stores it in output if given; else uploads it, but only when scaled differs from the last upload. */
void __fastcall render_projection_set_constants(bool scaled, real const *projection, real *output);

/* Gets the back buffers and the depth buffer and makes the textures that read from them. */
bool __fastcall frame_buffers_create();

/* Sets the states to draw untextured shapes in screen coordinates with vertex colors. */
void __fastcall immediate_draw_begin_screen();

/* Sets the states to draw blended rectangles of one color in screen coordinates. */
void __fastcall solid_rectangle_begin();

/* Sets opacity, depth scale and stencil as needed for a visible entry. If setup is true and the level
   section has water data, also uploads the ripple matrices and water constants. */
void __stdcall visible_entry_begin_draw(short index, long mode, bool setup);

/* Sets opacity, depth scale and stencil back after a visible entry was drawn. */
void __fastcall visible_entry_end_draw(short index, long mode, bool texture_applied);

/* Draws the visibility tests of the view's lens flares, without writing color or depth. */
void __fastcall lens_flares_test_visibility();

/* Shows the frame that was drawn. If bitmap_address is not 0, first copies the pixels to that bitmap of 32-bit
   colors. A nonzero low byte of read_depth_buffer selects the depth buffer instead of the back buffer. */
void __fastcall back_buffer_swap(long bitmap_address, long read_depth_buffer);

/* Uploads the view's projection, the camera's axes and position, and the scale and offset from the view to
   pixels. mode is an e_view_mode, of which only _view_mode_small counts here: some callers pass the number of
   a target. */
void __fastcall render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode);

/* Gets a visible part's material, its position and priority for sorting and, if it has one, its sort
   plane. Returns false for missing geometry or a broken surface. */
bool __fastcall visible_part_get_sort_info(
	short index, s_visible_part_sort_context *context, short part, short region_index);

/* Covers the view with a color in one of the blend modes of e_screen_flash_blend, for a screen flash. */
void __fastcall screen_flash_draw(void);

/* Draws a rotated sprite of a width and a height at a point in the world. */
void __stdcall sprite_draw(point3f const *point, real width, real height, real cosine, real sine, dword color);

/* Fills the texture stages of the shader state from a pass's list of bindings. */
void __fastcall shader_load_textures(s_render_reset_state *state, word const *range);

/* Applies a pass of a shader through shader_pass_apply. If something else changed the shader state, it is
   reset first, and the light settings of the shader's tag are kept for the pass, or zeros when it has
   none. scale chooses the detail of its textures: k_shader_scale_for_full_detail for what has no size on the
   screen, and for placed models, whose textures keep their detail as if they were near. */
#define k_shader_scale_for_full_detail 10000.0f
void __fastcall shader_pass_set(long tag, long group, long stage, long pass_index, long variant, real scale);

/* Applies the requested pass or all passes of a shader stage, skipping variants without a vertex program. */
bool __stdcall shader_draw_to_target(
	long tag, long stage, long wanted_pass, long variant, long target, bool copy);

/* Draws the textures that a material's shader reads and that other shaders draw: up to two for a stage. */
void __fastcall shader_update_render_textures(long tag, long stage);

/* Applies the shader pass at the part's screen scale. Shadow casters get a depth offset. */
void __fastcall visible_part_apply_shader(
	byte const *source, long stage, byte screen_size_weight, short entry_index, long shader_tag, long group, long pass,
	long variant);

void __fastcall screen_effect_draw(
	long tag, real const *weights, long columns, long rows, s_filter_vector const *grid);

/* Draws placed models one by one. */
void __stdcall placement_draw_models(
	long tag, long context, long group, long stage, long pass, dword handle, byte *material);

/* Draws a batch of placed quads with the vertex program of their type. */
void __stdcall placement_draw_quads(
	long tag, long context, long group, long stage, long pass, dword handle, byte *material);

/* Draws a batch of _placement_quads_second, the same way as _placement_quads. */
void __stdcall placement_draw_type_four_quads(
	long tag, long context, long group, long stage, long pass, dword handle, byte *material);

void __stdcall placement_draw_flat_shapes(
	long tag, long context, long group, long stage, long pass, dword handle, byte *material);

/* Sets constants and up to three bitmaps for screen quads. preserve skips the usual render state and pixel
   shader setup. */
void __stdcall interface_quad_set_material(void *material);

/* Draws a whole model without an object from given node transforms, if its sections are loaded. Uses the
   passes of the transparent stage, and only parts that take no light from a lightmap. */
void __fastcall render_model_draw_with_nodes(long tag, transform4x3f const *nodes);

/* Replaces a string's escape characters and draws it with the given clip, scale, color and shadow. */
void __fastcall text_draw_string(
	short_rectangle2d const *bounds, word const *string, void const *clip, void const *position,
	long line_gap, real scale, long color, void const *shadow);

/* Draws a string in its bounds with the default color and scale. */
void __fastcall text_draw_string_in_bounds(short_rectangle2d *bounds, word const *text);

/* Starts the frame and updates the caches and gamma ramp. */
void __fastcall frame_apply_parameters(s_render_frame_parameters const *parameters);

/* Queues the marked parts of the visible entries of a level, each with its material. Entries of the first
   person view are only noted in their own lists. */
void __stdcall visible_entries_queue_marked_parts(long group, dword selection_mask, long level);

/* Draws sprites at the points or at segment midpoints aligned with the projected segments. Returns false
   if the bitmap request is pending. Filtered sprites draw only when the depth ramp changes their depth. */
bool __stdcall sprite_strip_draw(
	long tag, s_sprite_strip_point const *points, long count, long bitmap, real cosine, real sine,
	bool segments, bool perspective, bool filtered);

/* Draws a layer of a weather tag over the view from three moving textures, within its depth range. */
bool __stdcall weather_layer_draw(void *context);

/* Updates exposure when available and draws the requested bloom and lens flares. */
void __stdcall screen_effects_draw(bool show_lens_flares, bool draw_bloom);

/* Draws a quad with up to three bitmaps. */
void __stdcall interface_quad_draw(void const *request, void const *vertices);

/* Sets the bitmap, blend mode, transform and pixel shader for drawing a contrail ribbon. */
void __fastcall contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags);

/* Queues attachments and marked geometry for the view or, while a light is drawn, for that light. layer_mode
   is an e_depth_layer_mode. */
void __fastcall render_queues_build(long layer_mode);

/* Invalidates cached glyph entries and forgets the map's global rendering data. */
void render_map_end();

/* Releases the targets, the transparent queue, the font bitmap, the caches and the device. */
void render_device_dispose();

/* Makes a saved view the current one and resets the draw states. */
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);

/* Returns false for a disabled pass. Otherwise sets up the target and draw states for the mode. */
bool __stdcall render_mode_begin_pass(long mode);

void __fastcall view_stack_pop();

/* Draws the scene in one pass, or in two depth layers for a full-screen depth blur. */
void __fastcall render_view_draw_scene(bool skip_effects);

/* Resets timed screen effects, bloom settings, cached glyphs and visibility tests for a new map. */
void render_map_begin();

long __fastcall render_device_count_vblanks(void const *data);

/* Starts the renderer once: the device, the palettes, the default render and texture stage states, the
   render targets, the font bitmap, the caches, the visibility tests and the bloom settings. */
void render_device_initialize();

extern byte g_light_shader_rendering;
extern real g_render_viewport_scale;
extern s_transparent_queue_state g_transparent_queue;
extern byte const g_vertex_stream_descriptor_table[63][21];
extern byte g_render_shader_state_dirty;
extern byte g_sprite_render_state_dirty;
extern real g_fog_gamma_weight;
extern real g_fog_gamma;
extern byte g_object_shadows_rendering;

extern void *g_render_device;
__declspec(noinline) bool render_device_show_blank_frame();

#endif
