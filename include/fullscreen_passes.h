/* Draws a frame for one or more players. The renderer lights the models in each view, draws fog
   by depth and in moving sheets, copies the picture under the crosshair and blends screen transitions.
   Start at draw_all_views. Each player view has space for brightness measurements and selects
   one of two entries in the shared tone curve table. The frame renderer resets the brightness
   values and writes a curve that leaves every shade unchanged. */

#ifndef FULLSCREEN_PASSES_H
#define FULLSCREEN_PASSES_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_shader_input_context;
struct s_render_frame_view;
union point3f;
union vector3f;
struct s_light_transfer_definition;
struct point2f;
struct color3f;
struct s_coefficient_layout;
struct s_render_model_matrix_set;

/* One triangle corner stores a block index as a real and four weights.
   The triangle sampler assumes ten blocks of 16 reals per node.
   The selected block holds a base color and the changes that the weights apply to it. */
struct s_sample_point
{
	real index;
	real weight[4];
};

/* Each player view keeps its current and smoothed brightness values.
   The renderer uses them to build the exposure curve. */
struct s_exposure_range
{
	real low, high, average;
	real smoothed_low, smoothed_high, smoothed_average;
};

struct s_exposure_curve_state
{
	s_exposure_range range;
	real *histogram;
	long histogram_index;  /* View index, clamped to 0 or 1 when selecting the exposure curve. */
};

struct s_exposure_state
{
	s_exposure_curve_state curve;
	dword frame_count;
};
CHECK_SIZE(s_exposure_state, 0x24);
CHECK_OFFSET(s_exposure_state, curve.histogram, 0x18);
CHECK_OFFSET(s_exposure_state, curve.histogram_index, 0x1c);
CHECK_OFFSET(s_exposure_state, frame_count, 0x20);

/* Draws count views from source, including the interface. Sets the frame mode, player view count
   (players) and split screen layout. A cutscene shares one player view.
   A nonzero is_interface_view selects the interface. For a player view, the renderer draws
   a valid object camera first. It also draws the player unless the object camera replaces that view.
   Despite the const pointer, drawing can change the source views' far distances and exposure.
   If the physics scratch pool is in use, drawing releases both overflow pools and restores
   only the scratch pool. */
void __fastcall draw_all_views(
	long mode, long count, long players, long layout, s_render_frame_view const *source);

/* Starts a model with no object, no function source and a default light from above. */
void __fastcall render_context_initialize(s_shader_input_context *context);

/* Resets the pool that supplies temporary memory during a frame. */
void __fastcall render_memory_initialize(void);

/* Returns a pointer to the data for a render memory handle, or NULL if the sign bit is set.
   The low 28 bits give the byte offset into render memory. */
real *__fastcall table_entry_data(long handle);

/* Clears the list of lit objects for this frame. For lighting that changes on a cycle, uses the
   sole sample or blends the two adjacent samples at the current phase. */
void __fastcall light_samples_update(void);

/* Caches light in each node's coordinates and returns true even when it skips the object.
   Each region uses up to two nodes. section_indices selects a section for each region at this
   detail level. The center is unused. A full table (24 objects) skips new objects and returns true.
   A repeat object normally keeps its entry and returns true. In the PC version with full detail in
   split screen, a change of detail level discards the old entry and lights the object again.
   Only a failed render memory allocation returns false. */
bool __stdcall light_transfer_light_object(
	s_coefficient_layout const *layout, long detail_level, long object_index,
	s_render_model_matrix_set const *matrix_set, long region_count, byte const *section_indices,
	long render_model_index, point3f const *center);

/* Returns the shared vertex stream with its offsets set to the section's light weights.
   Uses the object's cached detail level and waits for the weights to load.
   Returns NULL for an uncached object, a missing section or a failed geometry read. */
void *__fastcall light_transfer_get_vertex_stream(
	long object_index, s_light_transfer_definition *definition, long section_index);

/* Loads the region's light into the vertex shader. Does nothing for an uncached object or a
   region without lit nodes. */
void __fastcall light_transfer_set_shader_constants(
	long object_index, s_coefficient_layout const *layout, long region_index);

/* Returns true if the object has a lighting entry this frame and writes the light color and direction.
   Interpolates RGB from point0 toward point1 and point2 by fraction0 and fraction1. Clamps each
   channel to 0 through 1 and writes the stored light direction times 0.8 to direction_out.
   Animated and fallback lighting can leave an old direction in the entry.
   A node past the last lit node selects node zero. Returns false if the object has no entry this frame. */
bool __fastcall light_transfer_sample_triangle(
	long object_index, long node_index, vector3f *direction_out, long region_index, s_sample_point const *point0,
	s_sample_point const *point1, s_sample_point const *point2, real fraction0, real fraction1,
	vector3f *result);

/* Draws the whole target or just the camera rectangle with up to four bound textures. A target of
   NONE keeps the current target and uses the main target's dimensions. A blend of NONE keeps the blend mode.
   With use_depth, positive depth draws where the scene is at least that far away, negative depth
   where it is nearer than the absolute depth. scale multiplies the screen coordinates.
   distortion spreads the samples by that many target pixels. viewport_textures uses the camera
   rectangle for each texture. Otherwise each stage uses its own texture size. */
void __stdcall screen_quad_draw_textures(
	long target, long blend, dword color_write, bool use_depth, bool depth_write, real depth,
	real distortion, real scale, long count, bool full_surface, bool viewport_textures);

/* Copies the camera rectangle from one render target to another without filtering. */
void __stdcall render_target_copy(long texture, long target);

/* Copies the camera rectangle of the current screen target, averaging four samples if multiple is set.
   A target of NONE selects the half-size fog sheet target. */
void __stdcall render_target_copy_screen(long target, bool multiple);

/* Copies the part of the screen around the crosshair, at the given scale, into a 64 by 64 texture. */
void __fastcall crosshair_capture_draw(point2f const *scale);

/* Returns true when it supplies the scaled position or the coordinates of one of four independently
   moving fog sheets.

   In each vertex callback, corner runs from 0 to 1 across bounds (left, right, top, bottom).
   Mode zero asks for position and modes 1 to 4 for texture coordinates. The callback writes four
   reals to attribute or returns false for an unused mode. */
bool __stdcall fog_sheets_blend_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused);

/* Returns true when it supplies position or one of the four texture attributes for cutting the sheets
   by scene depth. The attributes include the mapping from depth to fog coverage. */
bool __stdcall fog_sheets_depth_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused);

/* Returns true when it supplies position or the first texture coordinate for mapping the saved
   sheet coverage back onto the view. */
bool __stdcall fog_sheets_composite_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused);

/* Returns true when it supplies the requested position or texture attribute for the transition.
   Without warp or zoom, only position and the first texture coordinate are available. */
bool __stdcall screen_transition_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused);

/* Loads the ranges, amounts and plane from the view's s_fog_state into the vertex shader.
   The supplied camera position and direction determine the shader constants.
   Sets the device fog color and updates the moving sheets using the active frame's camera. */
void __fastcall fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction);

/* Returns true when it sets up the pixel shader to map depths from low to high in world units onto 0 to 1.
   Modes 0 to 3 select sprites, layered fog, sheets and weather.
   For sprites, configuration equal to (byte const *)NONE selects an extra texture.
   The other modes take an s_fog_state, s_fog_sheet_ramp or s_weather_layer_ramp respectively.
   A ramp that needs widening fails if its depth range is magnified near the camera.
   Otherwise center keeps the midpoint. If center is off, shift keeps the far end.
   If both are off, clip permits widening from the near end.
   For sheets and weather, a negative start requires both shift and clip.
   Returns false for an empty or unusable range.
   On success depth_out, if supplied, gets the adjusted start clamped to the camera's near plane.
   skip_state leaves the common render states alone while still applying the shader. */
bool __stdcall depth_ramp_set_pixel_shader(
	byte const *configuration, real low, real high, long mode, bool center, bool shift, bool clip,
	bool skip_state, real *depth_out);

/* Draws layers by depth or covers the view with one color, according to the fog mode.
   Skips the pass while drawing transparent objects. */
void __fastcall fog_layers_draw(void);

/* Sets up the four moving fog bitmaps and returns true to blend them into the half-size target. */
bool __stdcall fog_sheets_blend_begin(void *context);

/* Sets up the fog sheets for clipping by scene depth and returns true to draw the pass.
   The pass draws the fog on the screen or saves its coverage for later. */
bool __stdcall fog_sheets_depth_begin(void *context);

/* Sets up the saved fog sheet coverage and returns true to blend the fog color onto the screen. */
bool __stdcall fog_sheets_composite_begin(void *context);

/* Sets up a copy between render targets and returns true to draw it if blur or distortion is on.
   All three transition passes return false when both effects are off. */
bool __stdcall screen_transition_copy_begin(long context);

/* Sets up the screen tint and returns true to draw it if blur or distortion is on.
   Distortion uses the offset picture to move the samples. */
bool __stdcall screen_transition_distort_begin(long context);

/* Sets up the blur pass and returns true to draw it if blur or distortion is on.
   The pass blends four samples of the alternate target into the primary target, each at a different zoom. */
bool __stdcall screen_transition_blur_begin(long context);

/* Draws a bitmap on the screen or a transition target. Either simple or zero_simple_alpha selects
   a shader that scales the bitmap's alpha without the tint or transition fades.
   With zero_simple_alpha this shader sends zero alpha to the blender. Blending is always on.
   zero_tinted_alpha sets the tinted shader's output alpha to zero. On the alternate target
   it also selects the alternate blend operation with either shader.
   With inverse, the blender multiplies the source by the destination color and gives the
   destination itself zero weight. In the tinted shader, inverse also applies the initial
   and final transition fades.
   The optional rectangles give left, right, top and bottom in pixels. By default the whole image
   is centered on the 640 by 480 screen, shifted down by center_shift_y. Skips inactive transitions
   and nonpositive strengths, and caps strength at 1. The alternate target requires distortion. */
void __stdcall screen_transition_draw_bitmap(
	long tag, long bitmap_index, real const *source, real const *destination, long center_shift_y,
	color3f const *color, real strength, bool zero_tinted_alpha, bool inverse, bool alternate_target,
	bool screen_target, bool simple, bool zero_simple_alpha);

/* Adds two bitmaps to the picture at screen center with separate scales and angles in radians.
   first_alpha and second_alpha weight their colors. The picture underneath keeps its full strength.
   Skips an inactive transition or a tag of NONE. */
void __stdcall screen_transition_draw_rotating_layers(
	long tag, long first_bitmap, real first_alpha, real first_angle, real first_scale, long second_bitmap,
	real second_alpha, real second_angle, real second_scale, bool screen_target);

/* Scrolls pictures horizontally inside five fixed strips as game time advances. A tag of NONE draws nothing. */
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha);

#endif
