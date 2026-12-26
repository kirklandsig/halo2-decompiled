/* Each shader pass combines fixed material values, inputs from the scene and animated parameters. */

#ifndef SHADER_PASS_PARAMETERS_H
#define SHADER_PASS_PARAMETERS_H

#include "base_definitions.h"

struct s_view_grid_point;
struct short_rectangle2d;
struct s_display_setup;
struct s_render_reset_state;

/* The four indices select a material group, stage, pass and variant in that order. A new material tag or a
   different pass record reloads the fixed values. A switch can change the pixel program within the same
   pass. */
void __stdcall shader_pass_apply(
	s_render_reset_state *shader, long tag, long group, long stage, long pass_index, long variant, real scale);

/* Grouping keys by dependency lets a change of shader, view, light, object or object lighting mark all
   affected inputs at once without walking the table again. */
void __fastcall shader_inputs_build_change_masks();

/* Rendering starts at frame one with clip distances of 1/64 and 1024 units. A display with no known
   refresh rate defaults to 60 Hz. */
void __fastcall render_globals_set_defaults();

/* Each view spans one or more cells of the safe area. Its outer rectangle extends to the screen edges it
   touches. Its inner rectangle leaves a four-pixel margin along each split. */
void __fastcall split_screen_get_view_bounds(
	s_view_grid_point const *position, s_view_grid_point const *grid, s_view_grid_point const *span,
	short_rectangle2d *outer, short_rectangle2d *inner);

/* Applies the horizontal and vertical margins in pixels after scaling the 640 by 480 screen. */
void __fastcall render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin);

/* The active main menu uses the standard aspect ratio even on a widescreen display. */
byte __fastcall render_is_widescreen();

/* Frame modes 5 through 7 skip screen effects such as depth blur. */
bool __fastcall frame_mode_omits_screen_effects();

/* Truncation rounds toward zero, so a negative value with a fractional part needs one more step down. */
long __fastcall real_floored_to_long(real value);

/* Before each view is drawn, its camera and fog inputs need fresh values. */
void __fastcall shader_inputs_mark_view_changed(void);

/* HUD widgets also use the light change masks to refresh their colors between draws. */
void __fastcall shader_inputs_mark_light_changed(void);

/* The context supplies the object's function values and lighting. Clearing it always marks both sets of
   inputs for refresh, even when the context was already empty. */
void __fastcall shader_inputs_set_context(void *state);

extern __int64 g_render_frame_count;
extern s_display_setup g_render_display_setup;
extern byte g_video_widescreen_enabled;

#endif
