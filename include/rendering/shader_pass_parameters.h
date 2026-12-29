/* Shader passes combine material values, scene inputs and animation for each draw.
   This header also declares default render settings, display and split-screen bounds,
   widescreen and frame-mode queries, and the floor helper real_floored_to_long. */

#ifndef SHADER_PASS_PARAMETERS_H
#define SHADER_PASS_PARAMETERS_H

#include "base_definitions.h"

struct s_view_grid_point;
struct short_rectangle2d;
struct s_display_setup;
struct s_shader_pass_state;

extern __int64 g_render_frame_count;
extern s_display_setup g_render_display_setup;
extern byte g_video_widescreen_enabled;

/* Apply a shader pass to the graphics device, updating fixed values, scene inputs, animations,
   textures and device states. tag selects the material, group its level of detail, stage the render
   mode (e_render_mode), pass_index the pass and variant its version.
   scale controls texture detail. Visible parts use their scaled size on screen in pixels. Other draws
   can use a fixed value. Larger positive values favor finer textures.
   A change of material tag, pass definition or variant reloads fixed values. Animated values can override
   scene inputs. Texture detail bias uses the logarithm of 1 / scale, taking 100000 as the reciprocal
   if scale is nonpositive. */
void __stdcall shader_pass_apply(
	s_shader_pass_state *shader, long tag, long group, long stage, long pass_index, long variant, real scale);

/* Collect the inputs that depend on the shader, view, light, object or object lighting in a mask for each.
   A change of one of these can then mark all affected inputs without walking the table again. */
void __fastcall shader_inputs_build_change_masks();

/* Mark the inputs that depend on the view, such as camera and fog. Called before each view is drawn. */
void __fastcall shader_inputs_mark_view_changed(void);

/* Mark the inputs that depend on the light. A pass reads marked inputs again when it next uses them.
   HUD widgets also use these masks to refresh their colors between draws. */
void __fastcall shader_inputs_mark_light_changed(void);

/* Select the context that supplies function values and lighting to the shader inputs.
   Objects, the HUD and particles can each supply an s_shader_input_context. Beams use s_beam_shader_inputs.
   A change marks two sets of inputs for refresh: those that depend on the object and those that depend
   on its lighting. Reusing the same non-null context does nothing.
   Passing NULL always marks both sets. */
void __fastcall shader_inputs_set_context(void *context);

/* Set the state that rendering starts with: frame one and clip distances of 1/64 and 1024 units. A display
   with no known refresh rate defaults to 60 Hz. */
void __fastcall render_globals_set_defaults();

/* Compute the outer and inner rectangles of a split-screen view.
   position is the first cell of the view, counted from zero. grid and span give the screen and
   view sizes in cells. outer reaches the display edges the view touches. inner stays in the safe
   area with a four-pixel margin along each split. */
void __fastcall split_screen_get_view_bounds(
	s_view_grid_point const *position, s_view_grid_point const *grid, s_view_grid_point const *span,
	short_rectangle2d *outer, short_rectangle2d *inner);

/* Set the display's rectangle to the scaled 640 by 480 screen and the safe area to what the horizontal and
   vertical margins, in pixels, leave of it. */
void __fastcall render_set_screen_bounds(real scale, long horizontal_margin, long vertical_margin);

/* Return the widescreen setting, except that an active main menu with a loaded BSP (level geometry) returns
   false. */
byte __fastcall render_is_widescreen();

/* Tell whether the frame mode (e_frame_mode in timed_effect.h) skips screen effects such as depth blur.
   Modes 5 through 7 do, from k_first_frame_mode_without_screen_effects to k_last_unused_frame_mode. */
bool __fastcall frame_mode_omits_screen_effects();

/* Return the greatest integer that is not above the value. */
long __fastcall real_floored_to_long(real value);

#endif
