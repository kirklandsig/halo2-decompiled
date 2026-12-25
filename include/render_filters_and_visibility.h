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

/* Each bit at +0x1420 selects a texture stage. */
void __stdcall shader_state_bind_textures(byte *state);

/* Writes a range of the render states of a shader pass to the device. */
void __stdcall shader_state_apply_render_states(s_render_reset_state const *source, word const *range);

/* Puts back the render states that the current shader pass changed and forgets the pass and its textures.
   The level 3 is coarser than any real one, so the next use of a stage binds its bitmap. */
void __fastcall shader_state_reset(s_render_reset_state *state);

/* Fills the texture slots of a shader pass from the bitmaps of the material: tag, frame and detail bias. A
   material without a bitmap gets the default one of the render globals. */
void __fastcall shader_state_load_bitmaps(byte *state, word const *range);

/* Sets the stencil states for one of seven modes and remembers the mode. 0 turns the test off; 1 and 2
   write 0 and 255 where something is drawn. 3 draws only where bit 0 is clear, 4 where it is set, 5
   where it is clear, setting bit 1 there, and 6 where bits 0 and 1 are both clear. */
void __fastcall render_state_set_stencil_mode(short mode);

/* Mode 0 turns stippling and the sample alpha state off, 1 turns only stippling on, 2 only the sample
   alpha state. */
void __fastcall render_state_set_stipple_mode(short mode);

/* Allocates the values with which scripts override the bloom of a cutscene, in the saved game state. -1
   means that a value is not set. */
void __fastcall bloom_overrides_allocate(void);

/* Marks all visibility slots as not asked for in the new frame. A slot that nobody asks for again is
   released by visibility_slots_read_results. The frame modes 4 to 7 may draw the same frame once more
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

/* Writes the sampler states of each texture stage of a shader pass to the device. The range is packed as
   in shader_state_apply_render_states, one entry a stage; the smaller settings share a byte, 4 bits
   each. */
void __fastcall shader_state_apply_samplers(byte const *state, word const *range);

/* Sets the pixel shader for weather particles: textured points, or plain lines when alternate is set. The
   result is always true. */
bool __fastcall weather_particles_set_shader(bool alternate);

/* Draws a line strip of one color through a list of screen points. The device takes the color with red and
   blue exchanged. */
void __fastcall immediate_draw_line_strip(color4f const *color, s_screen_point const *points, short count);

/* Puts the pixel shader of a pass together from the combiner blocks that its current options select, and
   notes at +0x1520 of the state the stage each block starts at. */
void __fastcall shader_state_build_combiners(byte *state);

/* Sets the states and the pixel shader that turn the view into gray levels to measure its brightness: 0.30
   of the red, 0.59 of the green and 0.11 of the blue. */
bool __stdcall luminance_filter_set_states(void *context);

/* Passes value to the water draw callback for a new test. */
bool __stdcall water_test_visibility(dword value);

/* Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp. */
void render_bsp_begin(void);

/* Draws the saved frame, render target 18, over the view. Its opacity is strength, 0 to 1, raised to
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

/* Blurs the shadow of an object, render target 10, with two passes to give it soft edges. */
void __fastcall shadow_map_blur(void);

/* The near layer (target 18) uses first as its blur pass count. */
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
