/* Shader passes combine material values, scene inputs and animation for each draw.
   The renderer also sets the display bounds and divides the safe area among split-screen views. */

#ifndef SHADER_PASS_PARAMETERS_H
#define SHADER_PASS_PARAMETERS_H

#include "base_definitions.h"

struct s_view_grid_point;
struct short_rectangle2d;
struct s_display_setup;
struct s_render_reset_state;

extern __int64 g_render_frame_count;
extern s_display_setup g_render_display_setup;
extern byte g_video_widescreen_enabled;

/* Select the material tag, detail group, render stage, pass and variant. A change of material tag,
   pass definition or variant reloads fixed values. Animated values can override scene inputs.
   Texture detail bias uses the logarithm of 1 / scale, taking 100000 as the reciprocal if scale is nonpositive. */
void __stdcall shader_pass_apply(
	s_render_reset_state *shader, long tag, long group, long stage, long pass_index, long variant, real scale);

/* Grouping keys by dependency lets a change of shader, view, light, object or object lighting mark all
   affected inputs at once without walking the table again. */
void __fastcall shader_inputs_build_change_masks();

/* Before each view is drawn, its camera and fog inputs need fresh values. */
void __fastcall shader_inputs_mark_view_changed(void);

/* HUD widgets also use the light change masks to refresh their colors between draws. */
void __fastcall shader_inputs_mark_light_changed(void);

/* Changing the object context marks its function values and lighting for refresh.
   Reusing the same non-null context does nothing. Passing NULL always marks both sets. */
void __fastcall shader_inputs_set_context(void *context);

/* Rendering starts at frame one with clip distances of 1/64 and 1024 units. A display with no known
   refresh rate defaults to 60 Hz. */
void __fastcall render_globals_set_defaults();

/* position is the first cell of the view, counted from zero. grid and span give the screen and
   view sizes in cells. outer reaches the display edges the view touches. inner stays in the safe
   area with a four-pixel margin along each split. */
void __fastcall split_screen_get_view_bounds(
	s_view_grid_point const *position, s_view_grid_point const *grid, s_view_grid_point const *span,
	short_rectangle2d *outer, short_rectangle2d *inner);

/* Applies the horizontal and vertical margins in pixels after scaling the 640 by 480 screen. */
void __fastcall render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin);

/* Return the widescreen setting, except that an active main menu with a loaded BSP returns false. */
byte __fastcall render_is_widescreen();

/* Frame modes 5 through 7 skip screen effects such as depth blur. */
bool __fastcall frame_mode_omits_screen_effects();

/* Truncation rounds toward zero, so a negative value with a fractional part needs one more step down. */
long __fastcall real_floored_to_long(real value);

#endif
