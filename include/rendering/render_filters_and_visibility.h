/* Sets up shader passes and device state, loads the drawing data for a level and finds
   the baked lighting at a point. Visibility tests decide whether to draw water and
   how far to fade lens flares in or out. Screen filters add blur, glow and fades.
   The sections below run from material setup through level lighting, visibility,
   lines and weather to filters. */

#ifndef RENDER_FILTERS_AND_VISIBILITY_H
#define RENDER_FILTERS_AND_VISIBILITY_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <xtl.h>

enum e_render_stencil_mode
{
	_stencil_mode_off = 0,
	_stencil_mode_write_0 = 1,
	_stencil_mode_write_255 = 2,
	_stencil_mode_bit_0_clear = 3,
	_stencil_mode_bit_0_set = 4,
	_stencil_mode_bit_0_clear_sets_bit_1 = 5,
	_stencil_mode_bits_0_and_1_clear = 6,
};

/* Stippling leaves out pixels by a pattern (stipple_pattern_for_opacity) to stand for opacity. */
enum e_render_stipple_mode
{
	_stipple_mode_off = 0,
	_stipple_mode_on = 1,
	_stipple_mode_sample_alpha = 2,
};

/* What the vertices of immediate drawing make up */
enum e_immediate_primitive
{
	_immediate_primitive_none = 0,
	_immediate_primitive_lines = 1,
	_immediate_primitive_line_strip = 2,
	_immediate_primitive_triangles = 3,
	_immediate_primitive_quads = 4,
};

struct s_shader_pass_state;
struct s_slot_key;
struct s_visibility_slot;
struct s_light_sample_list;
union vector3f;
union point3f;
struct color4f;
struct hash_table;

extern hash_table *g_transparent_plane_table;
extern real g_visibility_slot_byte_scale; /* Converts a stored byte to a visible fraction. */
extern bool g_light_samples_animated;
extern real g_stipple_opacity; /* Fraction of pixels to draw, from 0 to 1. */
extern long g_immediate_primitive_type; /* The e_immediate_primitive that is open. */
extern bool g_immediate_draw_active;

/* Shader passes and device state. The parameter state, an s_shader_pass_state (shader_pass_state.h), is the record of
   the last material and pass, with their textures and pixel program. */

/* Copies the tag, frame and detail bias of material bitmaps into the material's texture slots.
   The packed range selects entries in fixed_value_targets. Each entry names a source bitmap
   and a destination texture slot. A missing bitmap selects the default from the render globals. */
void __fastcall shader_state_load_bitmaps(s_shader_pass_state *state, word const *range);

/* Requests the bitmaps of the stages in texture_stage_mask for the next draw. A stage without a bitmap tag is
   skipped. Animation wraps at the bitmap count.
   Frames within 0.0001 of zero select image zero. Negative remainders select the default bitmap.
   A bound stage changes only for finer detail (0 is finest, 2 coarsest). */
void __stdcall shader_state_bind_textures(s_shader_pass_state *state);

/* Writes one sampler entry per stage in the packed range, starting with stage zero. */
void __fastcall shader_state_apply_samplers(s_shader_pass_state const *state, word const *range);

/* Writes the pass states selected by the packed starting index and count in *range. */
void __stdcall shader_state_apply_render_states(s_shader_pass_state const *state, word const *range);

/* Builds the pixel program for a pass from the blocks selected by its switches.
   Each block contains stages that mix colors or alpha values. The array part_first_stages records
   the first stage of each part of the program. */
void __fastcall shader_state_build_combiners(s_shader_pass_state *state);

/* Applies the variant's closing render states and forgets the pass, bitmap tags and detail levels. */
void __fastcall shader_state_reset(s_shader_pass_state *state);

/* Sets a render state on the device and keeps its value in the table of current states. */
void __fastcall device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

/* Applies and remembers the stencil mode. Modes 1 and 2 write a value.
   Modes 3 through 6 test bits. Mode 5 also sets bit 1 when bit 0 is clear
   and the depth test passes. */
void __fastcall render_state_set_stencil_mode(short mode);

/* Sets the states of a stipple mode. Each but _stipple_mode_off turns on just one of the two states. */
void __fastcall render_state_set_stipple_mode(short mode);

/* Ends the pass and clears its mode and target. Restores stipple opacity to within
   0.0001 of 1 and resets the pass's palette or shadow settings as needed. */
void __fastcall render_mode_end(void);

/* Level geometry and lighting */

/* Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp
   (a loaded section of the level). */
void render_bsp_begin(void);

/* Empties the table of transparent planes when a structure bsp is let go. */
void render_bsp_end(void);

/* Returns true if the first lightmap's bitmap tag is not NONE and its checksum
   matches the loaded structure bsp. */
bool __fastcall lightmap_matches_structure(void);

/* Tests for a full 640 by 480 viewport with at most one player view. */
bool __fastcall render_view_is_full_screen(void);

/* Blends two sets of order * order lighting coefficients. A fraction of 0 selects first and 1 selects second. */
void __fastcall spherical_harmonics_interpolate(
	const real *first, const real *second, long order, real fraction, real *out);

/* Finds the lighting at a point. Pass the current lightmap's samples as source.
   The function reads the count from the current lightmap and the entries from source.
   Static lighting blends the nearest sample with the nearest other sample at least
   90 degrees away as seen from the point. The projection onto their segment sets the blend.
   Both searches stop short of 1024 world units. The first defaults to sample zero.
   A missing second sample or separation of 0.0001 or less leaves the first unchanged.
   Allow order squared coefficients per color. Stored samples support order at most 3.
   Animated lighting needs nine per color even at lower orders. With no samples,
   the green fallback supports order up to 4. Both paths leave direction unchanged. */
void __stdcall light_samples_evaluate_at_point(
	s_light_sample_list const *source, real *red, real *green, real *blue, byte order,
	vector3f *direction, point3f const *position);

/* Visibility of water and lens flares. A test draws a shape while the device counts its visible pixels. Each test has
   a slot (visibility_slot.h), which keeps the data for the draw callback and the visible fraction. Drawing requests
   its slots again in every frame. Three sets of tests take turns by frame. The renderer checks for a count
   two frames after the draw when result reads are enabled. A pending count leaves visibility unchanged. */

/* Starts a frame's visibility tests. Always clears the selected view. If the frame qualifies, turns the tests on and
   marks every slot unrequested.
   A nonnegative frame qualifies if it advances or the saved frame is zero.
   Unused frame modes also accept repeats but read no results. Other frames disable tests. */
void __fastcall visibility_slots_begin_frame(void);

/* Selects the view for visibility tests. Disabled tests or a depth layer release
   all slots without changing the view. Passing NONE does nothing. */
void __fastcall visibility_slots_begin_view(long view_index);

/* Updates the visible fractions of this view's slots from the test set of two frames ago, at most once per view per
   frame.
   Pending tests leave visibility unchanged and can delay results. Water takes the
   visible fraction of the latest stored area directly. Flares fade toward it.
   Zero area clears visibility. Otherwise one visible pixel keeps the byte at least 1.
   Releases slots the view no longer requests. */
void __fastcall visibility_slots_read_results(void);

/* Reuses a matching slot or claims one of 511. The first request each frame copies size bytes
   of callback data. The caller must keep size at or below 24. Returns NONE for a full table
   without a match, disabled tests, no current view, a scaled frame or a depth layer. */
long __fastcall visibility_slot_find_or_add(s_slot_key *key, const void *data, long size);

/* Links slot_index to linked_index. Passing NONE for linked_index clears the link.
   Requires active tests, a selected view and indices in range. Ownership and view
   membership are checked when reading the fraction. */
void __fastcall visibility_slot_set_link(long linked_index, long slot_index);

/* Returns the visible fraction in [0, 1], or 1 if the slot has no owner or nobody requests
   it this frame. Unless skip_link is set, multiplies the result by the linked slot's fraction.
   The linked slot must also have an owner and a request this frame. It must belong to the
   same view and have no link of its own. */
real __fastcall visibility_slot_get_fraction(s_visibility_slot *slot, bool skip_link);

/* Requests a visibility test and returns true if the renderer should draw this view's water.
   water_state holds the address of the water plane. All water requests for a view share one slot.
   The draw callback gets a pointer to the address saved by the first request that frame.
   Returns false without a slot or when the bit for the test set from two frames ago
   is set and the stored fraction is zero. The bit persists until release.
   The fraction can come from another test. A pending result leaves it unchanged. */
bool __stdcall water_test_visibility(dword water_state);

/* Immediate drawing and weather */

/* Draws a line strip of one color through a list of screen points. The device takes the color with red and
   blue exchanged. */
void __fastcall immediate_draw_line_strip(color4f const *color, short_point2d const *points, short count);

/* Ends the open primitive and leaves the immediate drawing mode. */
void __fastcall immediate_draw_finish(void);

/* Selects the weather pixel shader and always returns true.
   Lines use the vertex color alone. Points multiply it by the color of the texture. */
bool __fastcall weather_particles_set_shader(bool lines);

/* Timed effects and screen filters */

/* Interpolates one of the 32 effect values that scripts animate and returns the result clamped to [0, 1].
   Equal times select the start value before clamping.
   Returns zero for an invalid index or missing effect state. */
real __fastcall timed_effect_get_value(long index);

/* Allocates the values with which scripts override the bloom of a cutscene, in the saved game state. -1
   means that a value is not set. */
void __fastcall bloom_overrides_allocate(void);

/* Sets up the brightness measurement and always returns true so the screen quad draws.
   Uses about 30 percent red, 59 percent green and 11 percent blue. Ignores context. */
bool __stdcall luminance_filter_set_states(void *context);

/* Draws the saved screen over the view. The opacity is strength, capped at 1, to the power of exponent. A negative
   exponent counts as zero.
   Nonpositive strength skips the draw. */
void __stdcall render_filter_fade_saved_frame(real strength, real exponent);

/* What to pass for configure and full_surface in the two blurs below. The window is the part of the target that the
   current view covers. */
enum
{
	k_configure_blur_shader = 1,

	k_blur_window_only = 0,
	k_blur_whole_target = 1
};

/* Blurs the image along lines through its center. The radius argument sets how far the
   samples move toward and away from the center. The spread doubles each pass.
   low and high measure distance from the center. The distance reaches one at the
   middle of an edge and stays at one farther out, including at the corners.
   When low and high differ, the spread scales from zero at low to its full value at high.
   Draws to target and alternate in turn. An alternate of NONE reuses source.
   Zero passes leave the image in source. Unless output is NONE or already holds the image,
   copies the camera rectangle to output even with full_surface set.
   Returns the target holding the final image. */
long __fastcall render_filter_radial_blur(
	long pass_count, long source, real radius, real low, real high, long target, long alternate, long output,
	bool configure, bool full_surface, real brightness_weight);

/* Blurs the image by combining four samples around each pixel. Distortion sets their spread, which grows
   by a factor of 1 + falloff each pass. A fractional last pass narrows it.
   Targets and return value follow render_filter_radial_blur.
   For both blurs full_surface makes each blur pass cover the entire target.
   This function reads only the low byte of full_surface and configure.
   Without configure the current pixel shader mixes the samples, so the caller must set one.
   When configure is set, the blur sets its own shader, which favors brighter samples according to brightness_weight
   and multiplies mean alpha by 1 + alpha_boost.
   Both values are clamped to [0, 1]. Radial blur uses an alpha boost of zero. */
long __fastcall render_filter_blur(
	long source, real passes, real distortion, real falloff, long target, long alternate, long output,
	long configure, long full_surface, real brightness_weight, real alpha_boost);

/* Blurs the shadow of an object with two passes to give it soft edges. */
void __fastcall shadow_map_blur(void);

/* Blurs and combines the near layer in the screen copy and the far layer in the main target.
   Depth is the split distance from the camera in world units. Pass counts between 0 and 1
   mix sharp and blurred images. Does nothing if neither count is positive. */
void __stdcall render_filter_depth_of_field(real near_passes, real far_passes, real depth);

/* Adds glow from blurred color above the threshold and an optional mask in the view's alpha.
   Strength (0 to 1) scales the color. Blend reduces glow over bright colors.
   Cutscene settings can override the arguments and set the mask's contribution.
   Discarding the destination leaves only glow. If strength and mask contribution are
   both zero, even that draw is skipped. */
void __stdcall render_filter_bloom(
	real passes, real brightness_threshold, real strength, real falloff, real brightness_weight,
	bool blend, bool discard_destination);

#endif
