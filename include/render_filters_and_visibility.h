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

/* Stippling leaves out pixels by a pattern (opacity_mask_for_value) to stand for opacity. */
enum e_render_stipple_mode
{
	_stipple_mode_off = 0,
	_stipple_mode_on = 1,
	_stipple_mode_sample_alpha = 2,
};

struct s_render_reset_state;
struct s_slot_key;
struct s_visibility_slot;
struct s_light_sample_source;
union vector3f;
union point3f;
struct color4f;
struct hash_table;

extern hash_table *g_transparent_plane_table;
extern real g_visibility_slot_byte_scale; /* Converts a stored byte to a visible fraction. */
extern bool g_light_samples_animated;
extern real g_stipple_opacity; /* Fraction of pixels to draw, from 0 to 1. */
extern long g_immediate_primitive_type;
extern bool g_immediate_draw_active;

/* Shader passes and device state */

/* Copies the tag, frame and detail bias of material bitmaps into the material's texture slots.
   The packed range selects entries in fixed_value_targets. Each entry names a source bitmap
   and a destination texture slot. A missing bitmap selects the default from the render globals. */
void __fastcall shader_state_load_bitmaps(s_render_reset_state *state, word const *range);

/* Binds stages selected by texture_stage_mask. Animation wraps at the bitmap count.
   A bound stage changes only for a finer detail level (0 is finest, 2 coarsest). */
void __stdcall shader_state_bind_textures(s_render_reset_state *state);

/* Writes one sampler entry per stage in the packed range, starting with stage zero. */
void __fastcall shader_state_apply_samplers(s_render_reset_state const *state, word const *range);

/* Writes the pass states selected by the packed starting index and count in *range. */
void __stdcall shader_state_apply_render_states(s_render_reset_state const *source, word const *range);

/* Builds the pixel program for a pass from the blocks selected by its switches.
   Each block contains stages that mix colors or alpha values. The remapping array records
   the first stage of each part of the program. */
void __fastcall shader_state_build_combiners(s_render_reset_state *state);

/* Puts back the render states that the current shader pass changed and forgets the pass and its textures. */
void __fastcall shader_state_reset(s_render_reset_state *state);

/* Sets a render state on the device and keeps its value in the table of current states. */
void __fastcall device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

/* Applies and remembers the stencil mode. Modes 1 and 2 write a value, modes 3 to 6 test bits. */
void __fastcall render_state_set_stencil_mode(short mode);

/* Sets the states of a stipple mode. Each but _stipple_mode_off turns on just one of the two states. */
void __fastcall render_state_set_stipple_mode(short mode);

/* Restores stipple, palette and shadow settings for the pass and clears the active mode. */
void __fastcall render_mode_end(void);

/* Level geometry and lighting */

/* Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp
   (a loaded section of the level). */
void render_bsp_begin(void);

/* Empties the table of transparent planes when a structure bsp is let go. */
void render_bsp_end(void);

/* Tells whether the current lightmap has a bitmap and was made for the current structure bsp. */
bool __fastcall lightmap_matches_structure(void);

/* Tests for a full 640 by 480 viewport with at most one player view. */
bool __fastcall render_view_is_full_screen(void);

/* Blends order squared coefficients. A fraction of 0 selects first and 1 selects second. */
void __fastcall spherical_harmonics_interpolate(
	const real *first, const real *second, long order, real fraction, real *out);

/* Blends the nearest light sample with the nearest on the opposite side of the point.
   The point's projection onto the line between the samples sets the blend.
   source must be the samples of the current lightmap. The count comes from the lightmap
   and the entries come from source. Both searches stop at 1024 world units. The first
   defaults to sample zero. Without an opposite sample, the function copies the first.
   Each stored sample has nine coefficients per color, so keep order at most 3 when
   reading these samples. Allow order squared coefficients in each output array.
   Animated lighting always needs room for nine per color, even for a smaller order.
   Animated lighting and the green fallback for missing samples leave direction alone. */
void __stdcall light_samples_evaluate_at_point(
	s_light_sample_source const *source, real *red, real *green, real *blue, byte order,
	vector3f *direction, point3f const *position);

/* Visibility of water and lens flares */

/* Marks all visibility slots as not requested in the new frame. When visibility_slots_read_results
   reads a view's results, it releases that view's unrequested slots. The unused frame modes may
   draw the same frame once more and read no results. */
void __fastcall visibility_slots_begin_frame(void);

/* Selects the view for the slots. Disabled tests or a depth layer release the slots.
   Passing NONE leaves the slots and the selection alone. */
void __fastcall visibility_slots_begin_view(long view_index);

/* Reads the test set assigned to the view two frames ago, at most once per view per frame.
   A result can be older if a pending test prevented a new one. Water takes the measured
   fraction directly. Flares fade toward it. Releases slots the view no longer requests. */
void __fastcall visibility_slots_read_results(void);

/* Reuses a matching slot or claims one of 511. The first request each frame copies size bytes
   of callback data. The caller must keep size at or below 24. Returns NONE for a full table
   without a match, disabled tests, no current view, a scaled frame or a depth layer. */
long __fastcall visibility_slot_find_or_add(s_slot_key *key, const void *data, long size);

/* Stores linked_index as the link of slot_index. Passing NONE for linked_index clears the link.
   When the link is used, visibility_slot_get_fraction multiplies the fraction of slot_index
   by the fraction of linked_index. Ignores invalid indices and requests outside an active player view. */
void __fastcall visibility_slot_set_link(long linked_index, long slot_index);

/* Returns the visible fraction in [0, 1], or 1 if the slot has no owner or nobody requests
   it this frame. Unless skip_link is set, multiplies the result by the linked slot's fraction.
   The linked slot must also have an owner and a request this frame. It must belong to the
   same view and have no link of its own. */
real __fastcall visibility_slot_get_fraction(s_visibility_slot *slot, bool skip_link);

/* Requests a visibility test and returns true if the renderer should draw this view's water.
   water_state holds the address of the water plane. All water requests for a view share one slot.
   The draw callback gets a pointer to the address saved by the first request that frame.
   The result is false without a slot. It is also false when the slot's bit
   is set in the test set used two frames ago and its stored visible fraction is zero.
   The bit stays set until the slot is released. A pending test leaves the stored fraction unchanged. */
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

/* Interpolates one of 32 values and clamps it to [0, 1]. Equal times give the start value.
   Returns zero for an invalid index or missing effect state. */
real __fastcall timed_effect_get_value(long index);

/* Allocates the values with which scripts override the bloom of a cutscene, in the saved game state. -1
   means that a value is not set. */
void __fastcall bloom_overrides_allocate(void);

/* Sets up the brightness measurement and always returns true so the screen quad draws.
   Uses 30 percent red, 59 percent green and 11 percent blue. Ignores context. */
bool __stdcall luminance_filter_set_states(void *context);

/* Draws the saved screen with opacity equal to strength capped at 1 raised to a nonnegative exponent.
   Nonpositive strength skips the draw. */
void __stdcall render_filter_fade_saved_frame(real strength, real exponent);

/* Blurs the image along lines through its center. The radius argument sets how far the
   samples move toward and away from the center. The spread doubles each pass.
   low and high measure distance from the center. The distance reaches one at the
   middle of an edge and stays at one farther out, including at the corners.
   When low and high differ, the spread scales from zero at low to its full value at high.
   Draws to target and alternate in turn. An alternate of NONE reuses source.
   With zero passes the result is source. Unless output is NONE, copies the camera rectangle
   of the result to output, even when full_surface is set.
   Returns the target holding the result. */
long __fastcall render_filter_radial_blur(
	long count, long source, real radius, real low, real high, long target, long alternate, long output,
	bool configure, bool full_surface, real brightness_weight);

/* Blurs the image by combining four samples around each pixel. Distortion sets their spread, which grows
   by a factor of 1 + falloff each pass. A fractional last pass narrows it.
   Targets and return value follow render_filter_radial_blur.
   For both blurs full_surface makes each blur pass cover the entire target.
   When configure is set, the shader favors brighter samples according to brightness_weight
   and multiplies mean alpha by 1 + alpha_boost.
   Both values are clamped to [0, 1]. Radial blur uses an alpha boost of zero. */
long __fastcall render_filter_blur(
	long source, real passes, real distortion, real falloff, long target, long alternate, long output,
	long configure, long full_surface, real brightness_weight, real alpha_boost);

/* Blurs the shadow of an object with two passes to give it soft edges. */
void __fastcall shadow_map_blur(void);

/* Blurs the near layer in the screen copy and the far layer in the main target. Depth is the
   split distance from the camera in world units. Pass counts between 0 and 1 mix the sharp
   and blurred images. Does nothing if neither count is positive. */
void __stdcall render_filter_depth_of_field(real near_passes, real far_passes, real depth);

/* Adds a glow from blurred color above the threshold and any glow mask in the view's alpha.
   Strength (0 to 1) scales the color. The mask can still produce a glow at zero strength.
   Blend reduces glow over bright colors. Discarding the destination leaves just the glow.
   Cutscene settings can override the arguments and set the mask's contribution. */
void __stdcall render_filter_bloom(
	real passes, real brightness_threshold, real strength, real falloff, real brightness_weight,
	bool blend, bool discard_destination);

#endif
