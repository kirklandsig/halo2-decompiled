/* Sets the order of the passes that draw a view, including lights, object shadows, sky, weather, lens
   flares, small placed models and the screen transition. */

#ifndef RENDER_LIGHTS_SHADOWS_SKY_H
#define RENDER_LIGHTS_SHADOWS_SKY_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Which passes a view gets. Other numbers would give a world without lights and shadows, but nothing asks for
   them. */
enum e_view_passes
{
	_view_passes_world = 1,
	/* no sky, fog layers and sheets, water, first-person models or screen effects */
	_view_passes_interface_scene = 2,
	_view_passes_none = 5,
};

enum { k_placement_visible_cell_limit = 256 };

/* The part of the sky tag that places its render model around the camera. */
struct s_sky_model_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[8];
	byte flags;  /* s_sky_tag in scenario_skies.h */
	byte unknown11[3];
	real scale;
	real camera_position_scale;  /* fraction of the camera movement that the sky follows */
	byte unknown1c[0x80 - 0x1c];  /* includes ambient light, fog and bloom settings */
	real yaw;  /* radians about the vertical axis */
};
CHECK_SIZE(s_sky_model_view, 0x84);
CHECK_OFFSET(s_sky_model_view, render_model_index, 0x4);
CHECK_OFFSET(s_sky_model_view, scale, 0x14);
CHECK_OFFSET(s_sky_model_view, camera_position_scale, 0x18);
CHECK_OFFSET(s_sky_model_view, yaw, 0x80);

struct s_placement_table_view;
struct s_placement_tint_settings;
struct color3f;
struct s_lens_flare_record;
union point3f;
union vector3f;
struct s_geometry_stream;
struct s_level_lightmap;
struct transform4x3f;
struct s_visible_lists_view;
struct s_light_shape_view;
struct s_light_frame_view;
struct s_light_projection_definition;
struct s_saved_lens_flare_list;
struct s_octree_output;

extern real g_render_detail_scale;
extern long g_render_object_detail_level_limit;
extern byte g_render_placements_enabled;
extern real g_render_object_screen_size_scale;
extern byte g_lens_flare_depth_test_enabled;
extern s_saved_lens_flare_list g_lens_flare_glow_list;
extern s_octree_output g_placement_visible_cells[k_placement_visible_cell_limit];

/* Two to four views reduce detail and disable shadows, glow, placements and the two extra
   passes around the lights. */
void __fastcall render_set_split_screen_detail(long view_count);

/* Draws the passes selected by e_view_passes. queue_layer_mode selects the geometry and layer_mode
   sets the depth range. Both use e_depth_layer_mode. split_distance is in world units from the camera.
   A transition or blackout skips the scene. _view_passes_none builds queues only. */
void __stdcall render_view_passes(
	long passes, bool draw_transparent, bool show_lens_flares, bool draw_bloom,
	long queue_layer_mode, long layer_mode, real split_distance);

/* Ends the transition and clears both its timing and its drawing state. */
void __fastcall screen_transition_reset(void);

/* Starts a transition now. Zero selects timed progress. Otherwise the renderer reads a real
   at progress_address each frame, clamps it to [0, 1] and keeps the transition active even at 1. */
void __fastcall screen_transition_start(long progress_address);

/* Turns g_camera_tumbling_axes about the camera's forward axis by 0.5 radians and about its up axis by 0.3
   radians for each unit of step, which is the elapsed time in seconds. */
void __stdcall camera_tumbling_axes_update(real step);

/* Resets every weather definition the map uses and sets the weather to full strength. */
void __fastcall weather_initialize(void);

/* Caches the default pose of the sky model if this view uses a sky. */
void __fastcall sky_model_build_nodes(void);

/* Draws the current sky's model, with its node matrices moved into the sky's space. When the kept matrices
   belong to a model with another number of nodes, they are marked as invalid and nothing is drawn. */
void __fastcall sky_model_render(void);

/* Gets the scale of the current sky's model, or 1 when there is none. */
real __fastcall sky_get_scale(void);

/* Adds offset to each position, then rotates, scales and shifts the matrices into sky space. Returns false
   without writing out if the view has no active sky. */
bool __stdcall sky_transform_matrices(
	vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);

/* Subtracts the object's position before transforming the nodes into sky space. Returns false without writing out
   if the view has no active sky. */
bool __fastcall sky_object_transform_nodes(
	long object_index, long count, transform4x3f const *matrices, transform4x3f *out);

/* Checks the first 64 sky lights for flares and places each flare 1023.875 units from the camera. */
void __fastcall sky_queue_light_flares();

/* Writes only the non-null outputs. Flares that store scale give white and amount 1. Others give scale 1. Alpha
   and amount range from 0 to 1. */
void __fastcall lens_flare_record_unpack(
	s_lens_flare_record const *record, long *tag, point3f *position, vector3f *direction, color3f *color,
	real *alpha, real *amount, real *scale);

/* Returns true if the player's view gets a visibility slot for the flare. Skips missing tags, nonpositive alpha
   and flares excluded by strength, camera mode or distance. */
bool __fastcall lens_flare_queue_for_view(
	long tag, bool for_first_person, long kind, long owner_index, long flare_index, point3f const *position,
	vector3f const *direction, color3f const *color, real alpha, real amount, real scale);

/* Draws flare elements only for positive combined attenuation. A flare can still be saved for the glow pass at
   zero attenuation. Always returns zero. */
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record);

/* Sets the light's colors, constants, screen bounds and shader for the following passes.
   For a game light, light_frame points at s_light_datum.frame and the renderer also reads the
   fades that follow it. Uses the whole viewport for light_index NONE or no usable sphere overlap. */
void __fastcall light_begin_rendering(
	long light_index, s_light_frame_view *light_frame, s_light_shape_view *light_shape,
	s_light_projection_definition *light_definition, real unused_scale, bool casts_shadow, real light_strength);

/* Finds the baked vertex colors of an instance of level geometry or, without is_instance, of a section of an
   object, and points them at the first vertex. Returns null if the resource has none. */
s_geometry_stream *__fastcall lightmap_get_vertex_color_stream(
	s_level_lightmap *lightmap, long index, bool is_instance, long section_index);

/* Walks up from the object to the first biped. Returns its camouflage strength clamped to 0 through 1, or zero if
   no biped is found. */
real __fastcall object_get_biped_transparency(long index);

/* Returns the opacity of an object and of its shadow, each from 0 to 255. */
void __fastcall object_get_distance_fades(long object_index, real distance, byte *object_opacity, byte *shadow_opacity);

/* Chooses level 0 (farthest) to 5 (nearest). definition points at the model tag's distance_settings.
   Missing or invalid distances use defaults. Writes the fraction from the far end of the distance band
   toward the near end, clamped to [0, 0.9999], before allowing the previous level to persist. */
long __fastcall object_choose_detail_level(
	long object_index, real distance, real const *definition, real *fraction);

/* Returns the node of section element_index, or NONE without a render model. */
long __fastcall render_model_section_get_node(long element_index, long tag_index);

/* Submits widgets for each listed object, its following siblings and their descendants.
   Only group 0, the camera view, also queues attached lens flares, sprite beams and liquids. */
void __fastcall visible_objects_submit_attachments(short group, s_visible_lists_view const *lists);

/* Draws one depth-sorted group for an object with an extra overlay shader, over a copy of the scene. */
void __stdcall overlay_object_render(void *payload);

/* Draws a batch of see-through objects that do not overlap on screen, over a copy of the scene. */
void __stdcall transparent_objects_render(void *payload);

/* Collects the octree's cells that are near the camera and in view, for drawing the placed models. */
void __stdcall placement_octree_find_visible(s_placement_table_view const *tree, point3f const *center);

/* Queues placed models in visible octree cells with loaded geometry and a visible cluster and sphere. */
void __fastcall placement_submit_visible(void);

/* Unpacks an instance's light and color. Tints the color between the two settings colors
   and fades the light toward gray. */
void __fastcall placement_get_instance_colors(
	s_placement_tint_settings const *settings, byte const *instance, color3f *light, color3f *color);

/* Unpacks a vector, each component from -1 to 1, out of three 4-bit fields. */
vector3f *__fastcall placement_unpack_up_vector(vector3f *out, dword packed);

/* Unpacks a vector, each component from -1 to 1, out of fields of 11, 11 and 10 bits. */
vector3f *__fastcall placement_unpack_direction(vector3f *out, dword packed);

/* Returns whether the bitmap has either scroll curve. Each speed is the change in texture offset over one period
   divided by the period, using 1 for a zero period. Missing curves give zero speed. */
bool __fastcall shader_get_scroll_speeds(long tag, long bitmap_index, real *speed_u, real *speed_v);

/* Selects a scalar for the shader from constants, fog layers and sheets, lighting, fades, screen effects
   or the local player's interface. */
real __fastcall shader_input_get_scalar(long selector);

/* Translates the pass setting stored in a shader into the number of a render mode. */
long __fastcall render_mode_from_shader_setting(long setting);

/* Gives the vertex declaration code of an element format. */
long __fastcall vertex_element_get_device_type(long format);

/* Gives the size in bytes of an element format. */
long __fastcall vertex_element_get_size(long format);

/* Interpolates x and y within rectangle (x0, x1, y0, y1) using the two fractions. Writes projected depth to
   out[2] and distance relative to the far plane to out[3], both scaled and clamped to 0 through 16777215. */
void __fastcall screen_quad_get_vertex_position(real const *rectangle, real const *fractions, real *out, real distance);

/* Mode 0 gives the corner position and mode 5 gives its plain coordinates. Modes 1 to 4 shift and scale
   texture coordinates and can pull them toward the center. An unavailable coordinate returns false. */
bool __stdcall screen_quad_get_vertex_attribute(
	long attribute, real const *rectangle, real const *coordinates, real *out, real const *parameters);

/* Writes pixel x and y and two depths to screen, and pixel half-width and half-height to extent. Returns false
   without writing either array unless radius and clip-space z are positive. */
bool __fastcall render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);

/* For the first sprite, computes strength from the viewing angle and updates the projected direction when possible.
   Blends width and height at the sprite's position along the beam using that strength. Leaves outputs alone
   without stretch settings. */
void __fastcall beam_get_facing_stretch(
	byte const *group_data, byte const *request, bool is_first_sprite, real position, real cosine, real *strength,
	real *horizontal, real *vertical, real *scales);

/* Limits each red, green and blue change to step before packing the color again. */
void __fastcall packed_color_approach(dword *current, dword const *target, real step);

/* Turns current through a fraction step of the angle to target and changes its length by at most step. Uses
   lengths clamped to [0.0001, 10]. For tiny or nearly collinear vectors, limits each component change instead. */
void __fastcall vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step);

#endif
