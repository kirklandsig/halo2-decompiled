/* Draws a frame for one or more players. The renderer lights the models in each view, draws fog
   by depth and in moving sheets, copies the picture under the crosshair and blends screen transitions.
   Start at draw_all_views. Each pass writes a picture called a render target.
   Each player view has space for brightness measurements and selects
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

/* One corner of a triangle, as light_transfer_sample_triangle reads it. It has the index of a block
   of light values, stored as a real, and four weights.
   The selected block holds a base color and the changes that the weights apply to it.
   The triangle sampler assumes ten blocks of 16 reals per node. A node positions a moving part
   of the model. */
struct s_sample_point
{
	real index;
	real weight[4];
};

/* Each view keeps current and smoothed brightness. The curve uses the smoothed values.
   The frame renderer resets both and writes an identity curve. */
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

/* What exposure_update does. The game only resets. */
enum e_exposure_mode
{
	_exposure_mode_reset = 0,
	_exposure_mode_table = 1,
	_exposure_mode_texture = 2,
	_exposure_mode_measure_only = 3,
};

/* Draws the count views of a frame from source, including the interface. mode is an e_frame_mode
   (timed_effect.h), players the number of player views and layout an e_split_screen_layout
   (render_frame_views.h).
   Nonzero is_interface_view selects the interface. A cutscene shares one player view.
   Each player view tries the object camera first. Both cameras need a vertical field of view
   above 0.0001 radians to draw the world. Only a cutscene lets the object camera replace
   the player view, even if its angle is too small to draw.
   Outside cutscenes each attempt clears the object camera and its replacement flag.
   Drawing can change far distances and exposure despite the const pointer.
   If the physics scratch pool is in use, drawing releases both overflow pools and restores
   only the scratch pool. */
void __fastcall draw_all_views(
	long mode, long count, long players, long layout, s_render_frame_view const *source);

/* Initializes shader inputs with no object or function source and a primary light from above. */
void __fastcall render_context_initialize(s_shader_input_context *context);

/* Resets the pool that supplies temporary memory during a frame. */
void __fastcall render_memory_initialize(void);

/* Returns a pointer to the data for a render memory handle, or NULL if the sign bit is set.
   The low 28 bits give the byte offset into render memory. */
real *__fastcall table_entry_data(long handle);

/* Clears the list of lit objects and rotates the level's stored lighting samples in place.
   Rotation requires a lightmap with a bitmap index and a checksum matching the loaded level section.
   A positive cycle length selects the sole sample or blends adjacent samples at the current phase. */
void __fastcall light_samples_update(void);

/* Samples the level's lighting at an object's nodes and caches it in their coordinates.
   Light transfer means that each vertex gets its light from weights stored with the model.
   Returns true unless render memory allocation fails.
   section_indices selects a section per region, with up to two lit nodes. center is unused.
   Skips cached objects, new objects beyond the 24-entry limit and lighting needing no storage.
   In full-detail split screen on PC, a detail change discards the old entry first.
   A zero byte count or an allocation failure then leaves the object uncached. */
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

/* Finds the cached light at a point in a triangle of an object's model. Returns true for a cached object.
   result then holds RGB clamped to 0 through 1 and direction_out the stored direction times 0.8.
   Animated and fallback lighting can leave an old direction.
   fraction0 and fraction1 weight point1 and point2. The remaining weight goes to point0.
   The region needs a lit node. An index past the last lit node selects node zero. */
bool __fastcall light_transfer_sample_triangle(
	long object_index, long node_index, vector3f *direction_out, long region_index, s_sample_point const *point0,
	s_sample_point const *point1, s_sample_point const *point2, real fraction0, real fraction1,
	vector3f *result);

/* Draws the whole target or its camera rectangle with up to four bound textures.
   NONE keeps the target or blend mode. A target of NONE uses the main target's dimensions.
   With use_depth, the renderer converts the absolute distance to buffer depth and clamps it.
   Nonnegative depth draws where the scene depth is at least that value, negative depth
   where the scene depth is less.
   scale multiplies screen coordinates. distortion spreads samples in target pixels.
   The whole target maps to each whole texture or, with viewport_textures, its camera rectangle.
   Drawing just part of the target samples the corresponding part of that rectangle. */
void __stdcall screen_quad_draw_textures(
	long target, long blend, dword color_write, bool use_depth, bool depth_write, real depth,
	real distortion, real scale, long count, bool full_surface, bool viewport_textures);

/* Copies the corresponding part of one render target into target's camera rectangle without filtering.
   texture is the index of the render target to read. Each source coordinate scales
   by the ratio of the texture dimension to the target dimension. */
void __stdcall render_target_copy(long texture, long target);

/* Copies the camera rectangle of the current screen target, averaging four samples if multiple is set.
   A target of NONE selects the half-size fog sheet target. */
void __stdcall render_target_copy_screen(long target, bool multiple);

/* Copies the part of the screen around the crosshair, at the given scale, into a 64 by 64 texture. */
void __fastcall crosshair_capture_draw(point2f const *scale);

/* Returns true when it supplies the scaled position or the coordinates of one of four independently
   moving fog sheets.

   In each vertex callback, corner runs from 0 to 1 across bounds (left, right, top, bottom).
   Mode zero asks for position and modes 1 to 4 for texture coordinates.
   Use the four reals in attribute only if the callback returns true. */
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
   Without warp or zoom, only position and the first texture coordinate are available.
   Requests for other texture coordinates can write all four values and still return false. */
bool __stdcall screen_transition_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused);

/* Loads fog ranges, amounts and the plane into the vertex shader using the supplied camera vectors.
   state points to the view's s_fog_state.
   Sets the device fog color. For sheet tags other than NONE and zero, the moving sheets
   use the active frame's camera. */
void __fastcall fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction);

/* What depth_ramp_set_pixel_shader fades */
enum e_depth_ramp_mode
{
	_depth_ramp_sprites = 0,
	_depth_ramp_layered_fog = 1,
	_depth_ramp_fog_sheets = 2,
	_depth_ramp_weather = 3,
};

/* Returns true when it sets up a fade from 0 to 1 over the adjusted depth range.
   low and high are distances in world units.
   mode is an e_depth_ramp_mode. For sprites, configuration
   of (byte const *)NONE selects an extra texture. Other modes take an s_fog_state,
   s_fog_sheet_ramp or s_weather_layer_ramp respectively.
   Both distances are divided by the far distance. Sprites and sheets magnify both by 256
   if the upper end is at most 1/256. Both ends then round down to multiples of 1/65536.
   Empty or reversed ranges fail. A range steeper than the mode allows must widen.
   Widening fails if magnified or no widening option is set.
   In order of precedence, center keeps the midpoint, shift the far end and clip the near end.
   Negative starts move to zero. Sprites and layered fog retain the fade reached there.
   Sheets and weather require both shift and clip for a negative start and restart the fade at zero.
   On success, optional depth_out gets the adjusted start clamped to the near plane.
   skip_state preserves common render states and still applies the pixel shader. */
bool __stdcall depth_ramp_set_pixel_shader(
	byte const *configuration, real low, real high, long mode, bool center, bool shift, bool clip,
	bool skip_state, real *depth_out);

/* Draws fog by depth for layer modes or when draws_layers_with_plane is set. Otherwise flat
   and plane modes blend one color at far depth if flat_amount is positive. Nearer pixels
   fail the depth test. Skips this pass while drawing transparent objects. */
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

/* Sets up blur and returns true to draw it if blur or distortion is on.
   Blends the average of four samples of the alternate target into the configured output.
   The transition selects the primary target for output and screen_transition_vertex
   supplies a different zoom for each sample. */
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
   is centered on the 640 by 480 screen, shifted down by center_shift_y. Requires blur or
   distortion and positive strength, capped at 1. The alternate target requires distortion. */
void __stdcall screen_transition_draw_bitmap(
	long tag, long bitmap_index, real const *source, real const *destination, long center_shift_y,
	color3f const *color, real strength, bool zero_tinted_alpha, bool inverse, bool alternate_target,
	bool screen_target, bool simple, bool zero_simple_alpha);

/* Adds two bitmaps at screen center with separate color weights and angles in radians.
   The larger scale sizes the rectangle from bitmap zero and, if positive, divides both
   texture scales. A zero texture scale becomes 1. The background keeps its full strength.
   Requires blur or distortion and a tag other than NONE. */
void __stdcall screen_transition_draw_rotating_layers(
	long tag, long first_bitmap, real first_alpha, real first_angle, real first_scale, long second_bitmap,
	real second_alpha, real second_angle, real second_scale, bool screen_target);

/* Scrolls pictures horizontally inside five fixed strips as game time advances. A tag of NONE draws nothing. */
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha);

#endif
