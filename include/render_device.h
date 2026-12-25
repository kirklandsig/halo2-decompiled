/* The core of the renderer: the graphics device and its frame buffers, vertex programs, texture stages and
   render targets, and the queue of transparent items that are drawn from back to front. */

#ifndef RENDER_DEVICE_H
#define RENDER_DEVICE_H

#include "base_definitions.h"
#include <xtl.h>

struct short_rectangle2d;
struct s_short_rectangle;
struct color4f;
struct s_bitmap_view;
struct s_bitmap_element;
struct s_shader_pixel_program_view;
struct s_network_session_state_view;
struct s_shader_cache;
struct s_cache_record;
struct s_stream_description;
struct s_shader_vertex_attributes_view;
struct s_shader_constant_state;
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
struct s_cache_record_state;

/* Sets up round ground shadows unless the bitmap request is still pending. A missing tag skips the bind
   but still allows setup. */
bool __fastcall simple_shadow_begin(void);

/* Sets the addressing and filters of a texture stage from one of eight modes. */
void __fastcall texture_stage_set_sampling_mode(long stage, long mode);

/* Sets the grayscale overlay for subsequent frames. The mode argument points to one byte per pixel. The
   count argument multiplies each pixel value before it is clamped to the range 0 to 255. */
void __fastcall screen_overlay_set_image(short_rectangle2d const *bounds, long mode, long count);

/* Draws a quad from four corners with position, texture coordinates and color. */
void __stdcall interface_quad_draw_corners(void *vertices);

void __fastcall solid_rectangle_draw(s_short_rectangle const *rectangle, color4f const *color);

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

/* Puts a bitmap of the wanted type, given as fallback, into a texture stage, or the default bitmap of that
   type when the tag has none. */
void __fastcall texture_stage_bind_typed_bitmap(
	short stage, long fallback, long tag, short fallback_index, short index, real priority);

/* Binds a bitmap and records its size. A missing tag, empty group or wrong type selects the default for
   that type. A pending request leaves the stage unchanged and returns true. */
bool __fastcall texture_stage_try_typed_bitmap(
	short stage, long tag, long fallback, short fallback_index, short index);

/* Gets the address and the row pitch of a bitmap's texture so that its pixels can be written. Without wait
   the caller must know that the device does not read those pixels. */
void *__fastcall bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch);

/* Puts a bitmap of a tag into a texture stage, or the default bitmap when it has no such one. */
bool __fastcall texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority);

/* Makes a render target the current one, with or without its depth buffer, and sets the viewport. */
void __fastcall surface_select_with_viewport(short index, short element, bool use_depth);

/* Selects a render target as a texture and records its dimensions. Targets 0 and 23 use the previous
   frame's buffer index and target 4 uses the current one. Targets 33 through 38 share a texture. */
void __fastcall texture_stage_bind_render_target(short stage, short index);

/* Gets the stipple pattern for an opacity from 0 to 1. */
dword *__fastcall opacity_mask_for_value(real value);

/* Sends the shader state's pixel program to the device and clears its changed mark. */
void __fastcall shader_state_apply_pixel_program(s_shader_pixel_program_view *state);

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

/* Adds the next vertex stream with its layout, and marks what changed. a is the buffer, b the stride and c
   the offset. */
void __fastcall vertex_stream_add(s_shader_cache *state, long a, long b, long c, byte const *descriptor);

/* Loads the program of a vertex shader tag that suits a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_variant(long mode, dword index, long tag);

/* Loads one of the global vertex shaders in the variant for a mode, and returns its input mask. */
dword __fastcall vertex_shader_select_global_variant(long mode, dword index, long slot_index);

/* Loads one of the global vertex shaders and returns its input mask. */
dword __fastcall vertex_shader_select_global(long index);

/* Takes the next free item of the transparent queue, or null when all 1024 are used. */
s_cache_record *__fastcall transparent_queue_new_item(void);

/* Uploads the scales and offsets that unpack compressed positions (flag 1) and texture coordinates (flag
   2). The bounds are pairs of lowest and highest values for x, y, z, u and v. */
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

/* Marks the depth layer inactive. If a depth layer mode is set, restores target 0 and the full depth
   range. */
bool __fastcall scene_restore_main_target(void);

/* Ends the drawing of a light or shadow: stencil and scissors off, main target and depth range back. */
void __fastcall light_pass_end(void);

/* Resets the shader state and marks the default render states to be set again. */
void __fastcall shader_state_invalidate(void);

/* Sends the shader state's changed vertex attribute values to the device. */
void __fastcall shader_state_apply_vertex_attributes(s_shader_vertex_attributes_view *state);

/* Sends the shader state's changed vertex constants to the device. */
void __fastcall shader_state_apply_vertex_constants(s_shader_constant_state *state);

void __fastcall object_render_state_pool_create(void);

/* Adds the current level section's sort planes to the table used to order transparent draws. */
void __fastcall transparent_planes_load(void);

/* Sorts the transparent items from back to front, draws each one with its callback and sets the opacity
   back. */
void __fastcall transparent_queue_draw(void);

/* Queues a draw for transparent_item_draw_geometry. */
bool __fastcall transparent_queue_add_geometry(
	long size, long a, long b, long c, long d, long e, long f, long g, void const *data,
	point3f const *position);

/* Uploads the transform or the node transforms of a visible entry to the vertex constants. */
void __fastcall visible_entry_set_transform(s_render_transform_record const *record);

/* Uploads the fog values for the vertex programs: the negated distance to the fog plane as a part of the
   planar fog's depth, from 0 to 1, and the intensities of the two fogs, that of the planar fog only
   when enabled. */
void __fastcall fog_set_vertex_constants(bool enabled);

void __fastcall vertex_shader_apply_current(void);

/* Sets the vertex format for vertices that are sent one by one, and applies it. */
void __fastcall vertex_format_select_immediate(long format);

/* Draws the transparent queue and drops the items that were drawn. */
bool __fastcall transparent_queue_draw_and_empty(void);

/* Queues a light beam, a row of glowing sprites along a direction, for sorted drawing. a is the object, b
   the beam's tag, first the direction, second the up vector, width the opacity and third the color. */
void __fastcall light_beam_queue_draw(
	long a, long b, point3f const *position, vector3f const *first, vector3f const *second, real scale,
	real width, vector3f const *third);

/* Queues a liquid effect, which liquid_draw draws, for sorted drawing. Without an endpoint it ends where
   it starts. The opacity from 0 to 1 is kept as a byte. */
void __fastcall liquid_queue_draw(
	byte type, long a, long b, long c, point3f const *position, point3f const *endpoint,
	vector3f const *first, vector3f const *second, real opacity);

/* Selects the alternate program index for part types 4 and 5. Returns true if the streams supply all the
   inputs required by the selected vertex program. */
bool __fastcall geometry_part_set_vertex_shader(
	long tag, byte const *selection, word const *kind, byte const *definition,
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

/* Disables color and depth writes for lens flare visibility tests. Frame modes 4 through 7 skip the tests. */
void __fastcall lens_flares_test_visibility();

/* Before drawing the overlay and swapping buffers, optionally copies pixels to a bitmap of format 10 or 11
   with no mipmaps. A nonzero low byte of front_value selects the depth buffer instead of the back
   buffer. */
void __fastcall back_buffer_swap(long bitmap_value, long front_value);

/* Uploads the view's projection, the camera's axes and position, and the scale and offset from the view to
   pixels. Mode 2 draws into a target of 128 by 128 pixels instead of the camera's bounds. */
void __fastcall render_view_set_constants(bool scaled, byte const *camera, real const *projection, long mode);

/* Gets a visible part's material, its position and priority for sorting and, if it has one, its sort
   plane. Writes an s_visible_part_info to out. Returns false for missing geometry or a broken surface. */
bool __fastcall visible_part_get_sort_info(short index, byte *out, short part, short transform_index);

/* Covers the view with a color in one of six blend modes, for a screen flash. */
void __fastcall screen_flash_draw(void);

/* Draws a rotated sprite of a width and a height at a point in the world. */
void __stdcall sprite_draw(point3f const *point, real width, real height, real cosine, real sine, dword color);

/* Fills the texture stages of the shader state from a pass's list of bindings. */
void __fastcall shader_load_textures(byte *state, word const *descriptor);

/* Applies a pass of a shader through shader_pass_apply. If something else changed the shader state, it is
   reset first, and the light settings of the shader's tag are kept for the pass, or zeros when it has
   none. */
void __fastcall shader_pass_set(long tag, long first, long second, long third, long fourth, real scale);

/* Applies the requested pass or all passes of a shader stage, skipping variants without a vertex program. */
bool __stdcall shader_draw_to_target(
	long tag, long stage, long wanted_pass, long variant, long target, bool copy);

/* Updates up to two rendered textures for the requested stage. Stage 15 can also request a screen copy. */
void __fastcall shader_update_render_textures(long tag, long stage);

/* Applies a shader pass for a part of a visible entry, scaled by its size on screen. The parameter tag is
   the stage of the pass and first the shader's tag. Stage 10 also adds an offset to the depth. */
void __fastcall visible_part_apply_shader(
	byte const *source, long tag, byte value, short index, long first, long second, long third,
	long fourth);

void __fastcall screen_effect_draw(
	long tag, real const *weights, long columns, long rows, s_filter_vector const *grid);

/* Draws placed models one by one. */
void __stdcall placement_draw_models(
	long tag, long context, long first, long second, long third, dword handle, byte *material);

/* Draws a batch of placed quads with the vertex program of their type. */
void __stdcall placement_draw_quads(
	long tag, long context, long first, long second, long third, dword handle, byte *material);

/* Draws a batch of placed quads of type 4 like those of type 3. */
void __stdcall draw_placement_type_4(
	long tag, long context, long first, long second, long third, dword handle, byte *material);

void __stdcall placement_draw_flat_shapes(
	long tag, long context, long first, long second, long third, dword handle, byte *material);

/* Sets constants and up to three bitmaps for screen quads. A nonzero byte at offset 0x97 skips the usual
   render state and pixel shader setup. */
void __stdcall interface_quad_set_material(void *material);

/* Draws a whole model without an object from given node transforms, if its sections are loaded. Uses the
   passes of stage 15 and skips the parts of types 0, 1 and 5. */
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

/* Updates exposure when available. The blur flag enables bloom and the finish flag adds lens flares after
   the scenario's screen effects. */
void __stdcall screen_effects_draw(bool finish, bool blur);

/* Draws a screen quad with up to three bitmaps blended as the request says, or with a set of four colors. */
void __stdcall interface_quad_draw(void const *request, void const *vertices);

/* Sets the bitmap, blend mode, transform and pixel shader for drawing a contrail ribbon. */
void __fastcall contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags);

/* Queues attachments and marked geometry for the active group. Only group 0 resets the transparent queue
   and submits effects, depth groups and placements. The menu uses its own effects and skips particles. */
void __fastcall render_queues_build(long mode);

/* Invalidates cached glyph entries and forgets the map's global rendering data. */
void render_map_end();

/* Releases the targets, the transparent queue, the font bitmap, the caches and the device. */
void render_device_dispose();

/* Activates the saved camera and resets the draw states. Mode 1 uses target 18 and other modes use target
   0. When the frame requests a clear, a changed filter limits it to color. */
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);

/* Returns false for a disabled pass. Otherwise sets up the target and draw states for the mode. */
bool __stdcall render_mode_begin_pass(long mode);

void __fastcall view_stack_pop();

/* Draws the scene in one pass unless a full-screen depth blur has a positive split distance and target 18
   is available. */
void __fastcall render_view_draw_scene(bool skip_effects);

/* Resets timed screen effects, bloom settings, cached glyphs and visibility tests for a new map. */
void render_map_begin();

long __fastcall render_device_count_vblanks(void const *data);

/* Starts the renderer once: the device, the palettes, the default render and texture stage states, the
   render targets, the font bitmap, the caches, the visibility tests and the bloom settings. */
void render_device_initialize();

extern byte g_light_shader_rendering;
extern real g_render_viewport_scale;
extern s_cache_record_state g_transparent_queue;
extern byte const g_vertex_stream_descriptor_table[63][21];
extern byte g_render_shader_state_dirty;
extern byte g_sprite_render_state_dirty;
extern real g_fog_gamma_weight;
extern real g_fog_gamma;
extern byte g_object_shadows_rendering;

#endif
