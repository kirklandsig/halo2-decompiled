/* Shader state, render filters and visibility tests. */

#ifndef RENDER_FILTERS_AND_VISIBILITY_H
#define RENDER_FILTERS_AND_VISIBILITY_H

#include "base_definitions.h"
#include <xtl.h>

struct s_render_reset_state;
struct s_slot_key;
struct s_visibility_slot;
struct s_light_sample_source;
union vector3f;
union point3f;
struct color4f;
struct s_screen_point;
struct hash_table;

/* Binds the textures of the stages in texture_stage_mask. A stage binds again only for a finer level. */
void __stdcall shader_state_bind_textures(s_render_reset_state *state);

/* Writes a range of the render states of a shader pass to the device. */
void __stdcall shader_state_apply_render_states(s_render_reset_state const *source, word const *range);

/* Puts back the render states that the current shader pass changed and forgets the pass and its textures. */
void __fastcall shader_state_reset(s_render_reset_state *state);

/* Fills the textures of the shader state from the bitmaps of the material: tag, frame and detail bias. A
   material without a bitmap gets the default one of the render globals. */
void __fastcall shader_state_load_bitmaps(s_render_reset_state *state, word const *range);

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

/* Sets the stencil states of a mode and remembers the mode. The first modes write a value where something is
   drawn, the others draw only where some bits have a value. */
void __fastcall render_state_set_stencil_mode(short mode);

/* Stippling leaves out pixels by a pattern (opacity_mask_for_value) to stand for opacity. */
enum e_render_stipple_mode
{
	_stipple_mode_off = 0,
	_stipple_mode_on = 1,
	_stipple_mode_sample_alpha = 2,
};

/* Sets the states of a stipple mode. Each but _stipple_mode_off turns on just one of the two states. */
void __fastcall render_state_set_stipple_mode(short mode);

/* Allocates the values with which scripts override the bloom of a cutscene, in the saved game state. -1
   means that a value is not set. */
void __fastcall bloom_overrides_allocate(void);

/* Marks all visibility slots as not asked for in the new frame. A slot that nobody asks for again is
   released by visibility_slots_read_results. The unused frame modes may draw the same frame once more
   and read no results. */
void __fastcall visibility_slots_begin_frame(void);

/* Returns the present value, 0 to 1, of one of the 32 timed effect values. It moves in a straight line
   from the start to the end value; with equal start and end times it stays at the start value. */
real __fastcall timed_effect_get_value(long index);

/* Names the player whose slots this view uses, or releases all slots when the tests are off or the view is
   drawn in depth layers. */
void __fastcall visibility_slots_begin_view(long player);

/* Reads the player's test set from two frames ago. */
void __fastcall visibility_slots_read_results(void);

/* Returns the matching slot index or allocates one of 511 slots. */
long __fastcall visibility_slot_find_or_add(s_slot_key *key, const void *data, long size);

/* Links the slot at index to the one at value, whose visible fraction then multiplies its own; NONE clears
   the link. */
void __fastcall visibility_slot_set_link(long value, long index);

/* Returns visibility from 0 to 1, or 1 for an unused or invalid slot. */
real __fastcall visibility_slot_get_fraction(s_visibility_slot *slot, bool skip);

/* Sets a render state on the device and keeps its value in the table of current states. */
void __fastcall device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

/* Empties the table of transparent planes when a structure bsp is let go. */
void render_bsp_end(void);

/* Tells whether the current lightmap has a bitmap and was made for the current structure bsp. */
bool __fastcall lightmap_matches_structure(void);

/* Tests for a full 640 by 480 viewport with at most one player view. */
bool __fastcall render_view_is_full_screen(void);

void __fastcall spherical_harmonics_interpolate(
	const real *first, const real *second, long size, real t, real *out);

/* Blends the nearest light sample with the nearest on the opposite side of the point, using the point's
   projection onto their line. */
void __stdcall light_samples_evaluate_at_point(
	s_light_sample_source const *source, real *red, real *green, real *blue, byte order,
	vector3f *direction, point3f const *position);

void __fastcall render_mode_end(void);

/* Ends the open primitive and leaves the immediate drawing mode. */
void __fastcall immediate_draw_finish(void);

/* Writes the sampler states of each texture stage of a shader pass to the device. The range has one entry
   for each stage. */
void __fastcall shader_state_apply_samplers(s_render_reset_state const *state, word const *range);

/* Sets the pixel shader for weather particles: textured points, or plain lines when alternate is set. The
   result is always true. */
bool __fastcall weather_particles_set_shader(bool alternate);

/* Draws a line strip of one color through a list of screen points. The device takes the color with red and
   blue exchanged. */
void __fastcall immediate_draw_line_strip(color4f const *color, s_screen_point const *points, short count);

/* Puts the pixel program of a pass together from the combiner blocks that its switches select, and notes in
   remapping the stage at which each part starts. */
void __fastcall shader_state_build_combiners(s_render_reset_state *state);

/* Sets the states and the pixel shader that turn the view into gray levels to measure its brightness: 0.30
   of the red, 0.59 of the green and 0.11 of the blue. */
bool __stdcall luminance_filter_set_states(void *context);

/* Passes value to the water draw callback for a new test. */
bool __stdcall water_test_visibility(dword value);

/* Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp. */
void render_bsp_begin(void);

/* Draws the saved copy of the screen over the view. Its opacity is strength, 0 to 1, raised to
   exponent. */
void __stdcall render_filter_fade_saved_frame(real strength, real exponent);

/* Blurs a target in passes along lines from its center, doubling the distance each time. */
long __fastcall render_filter_radial_blur(
	long count, long source, real radius, real low, real high, long target, long alternate, long output,
	bool configure, bool full_surface, real scale);

/* Blurs a target in passes of four samples, spread by distortion and 1 + falloff times wider in each
   further pass. passes can have a fraction, which narrows the last pass. The targets work as in
   render_filter_radial_blur. */
long __fastcall render_filter_blur(
	long source, real passes, real distortion, real falloff, long target, long alternate, long output,
	long configure, long full_surface, real scale, real offset);

/* Blurs the shadow of an object with two passes to give it soft edges. */
void __fastcall shadow_map_blur(void);

/* first and second are the blur pass counts of the near layer and of the far layer. */
void __stdcall render_filter_depth_of_field(real first, real second, real depth);

void __stdcall render_filter_bloom(
	real passes, real brightness_threshold, real strength, real falloff, real scale, bool blend, bool discard_destination);

extern hash_table *g_transparent_plane_table;
extern real g_visibility_slot_byte_scale;
extern bool g_light_samples_animated;
extern real g_stipple_opacity;
extern long g_immediate_primitive_type;
extern bool g_immediate_draw_active;

#endif
