/* The drawing of a frame from its views down to the passes that cover a whole view: the fog by depth and
   in drifting sheets, the brightness curve, the screen transition, the picture around the crosshair and
   copies between render targets. */

#ifndef FULLSCREEN_PASSES_H
#define FULLSCREEN_PASSES_H

#include "base_definitions.h"

struct s_shader_input_context;
struct s_render_frame_view;
union point3f;
union vector3f;
struct s_light_transfer_definition;
struct s_surface_size;
struct s_sample_point;
struct point2f;
struct color3f;
struct s_coefficient_layout;
struct s_render_model_matrix_set;

/* Resets the context that a model is drawn with: no object, no function source, a default light from above. */
void __fastcall render_context_initialize(s_shader_input_context *context);

/* Clears the list of lit objects and rotates each light sample by its angle for this frame. */
void __fastcall light_samples_update(void);

/* Resets the frame's render memory and draws player views for mode zero and interface views otherwise. If
   the physics scratch pool is in use, it is released before drawing and restored afterward. */
void __fastcall draw_all_views(
	long mode, long count, long players, long layout, s_render_frame_view const *source);

/* Clears the render memory, which is handed out in pieces during a frame, and its counts. */
void __fastcall render_memory_initialize(void);

real __fastcall distance_sq3f(point3f const *a, point3f const *b);
real __fastcall magnitude3d(vector3f const *v);

/* Gives the half size position and the moved, scaled coordinates of the four fog sheets for a corner. */
bool __stdcall fog_sheets_blend_vertex(long mode, real const *bounds, real const *t, real *out, long unused);

/* Gives the position and texture coordinate of a corner when the saved fog sheets go on the screen. */
bool __stdcall fog_sheets_composite_vertex(
	long mode, real const *bounds, real const *t, real *out, long unused);

/* Returns the per vertex lighting weights of a model section for a lit object, or null. */
void *__fastcall light_transfer_get_vertex_stream(
	long key, s_light_transfer_definition *definition, long entry_key);

/* Uses the low 28 bits of a render memory handle as a byte offset. A set sign bit gives null. */
real *__fastcall table_entry_data(long handle);

/* Loads the lighting worked out for a section of an object into the vertex shader. */
void __fastcall light_transfer_set_shader_constants(long key, s_surface_size const *size, long index);

/* Works out the light color at a point in a triangle of a lit object, each part from 0 to 1. scale_out
   gets the stored light direction multiplied by 0.8. Returns false if the object has no entry this
   frame. */
bool __fastcall light_transfer_sample_triangle(
	long key, long block, vector3f *scale_out, long index, s_sample_point const *point0,
	s_sample_point const *point1, s_sample_point const *point2, real fraction0, real fraction1,
	vector3f *result);

/* Gives the position, coordinates and depth mapping of a corner when fog sheets are cut by depth. */
bool __stdcall fog_sheets_depth_vertex(long mode, real const *bounds, real const *t, real *out, long unused);

/* Gives the position and coordinates of a corner in the screen transition, with its warp and zoom. */
bool __stdcall screen_transition_vertex(long mode, real const *bounds, real const *t, real *out, long unused);

/* Sets the states for a plain copy from one render target to another during the screen transition. */
bool __stdcall screen_transition_copy_begin(long context);

/* Sets the states for blending the fog color on the screen by the saved coverage of the fog sheets. */
bool __stdcall fog_sheets_composite_begin(void *context);

/* Tints the screen and optionally displaces the samples using the offset picture. */
bool __stdcall screen_transition_distort_begin(long context);

/* Sets the states for adding the average of four samples of the offset picture onto the target. */
bool __stdcall screen_transition_blur_begin(long context);

/* Copies the part of the screen around the crosshair, at the given scale, into a 64 by 64 texture. */
void __fastcall crosshair_capture_draw(point2f const *scale);

/* Draws the fog over the view: layers by depth, or one plain color, as the fog mode asks. */
void __fastcall fog_layers_draw(void);

/* Sets the states for blending the four moving fog bitmaps into the half size target. */
bool __stdcall fog_sheets_blend_begin(void *context);

/* Draws a rectangle on a target with up to four textures, their samples spread by a distance. */
void __stdcall screen_quad_draw_textures(
	long target, long blend, dword color_write, bool use_depth, bool depth_write, real depth,
	real distortion, real scale, long count, bool full_surface, bool viewport_textures);

/* Copies one render target to another without filtering. */
void __stdcall render_target_copy(long texture, long target);

/* Copies the current screen target to another, plainly or as the average of four samples. */
void __stdcall render_target_copy_screen(long target, bool multiple);

/* Draws a bitmap in the screen transition with a color and strength, on the screen or one of the
   transition's targets. */
void __stdcall screen_transition_draw_bitmap(
	long tag, long bitmap_index, real const *source, real const *destination, long center_shift_y,
	color3f const *color, real strength, bool blend, bool inverse, bool alternate_target,
	bool screen_target, bool simple, bool preserve_alpha);

/* Caches lighting in node space for up to 24 objects per frame. */
bool __stdcall light_transfer_light_object(
	s_coefficient_layout const *layout, long order, long object_index,
	s_render_model_matrix_set const *vertices, long count, byte const *indices, long tag,
	point3f const *center);

/* Draws two bitmaps of a tag over each other in the middle of the screen, each with its own angle, size
   and opacity. */
void __stdcall screen_transition_draw_rotating_layers(
	long tag, long first_bitmap, real first_alpha, real first_angle, real first_scale, long second_bitmap,
	real second_alpha, real second_angle, real second_scale, bool screen_target);

/* Draws the bitmaps of a tag as five strips across the whole screen that scroll with the game time. */
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha);

/* Maps scene depth from low to high onto a ramp from 0 to 1. */
bool __stdcall depth_ramp_set_pixel_shader(
	byte const *configuration, real low, real high, long mode, bool center, bool shift, bool clip,
	bool skip_state, real *depth_out);

/* Loads the fog ranges, amounts and plane into the vertex shader, sets the device fog color and updates
   the moving fog sheets. */
void __fastcall fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction);

/* Sets the states for cutting the fog sheets by scene depth, onto the screen or saved for later. */
bool __stdcall fog_sheets_depth_begin(void *context);

#endif
