/* Sets the order of the passes that draw a view, including lights, object shadows, sky, weather, lens
   flares, small placed models and the screen transition. */

#ifndef RENDER_LIGHTS_SHADOWS_SKY_H
#define RENDER_LIGHTS_SHADOWS_SKY_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sky_model_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[0x14 - 8];
	real scale;
	real camera_position_scale;
	byte unknown1c[0x80 - 0x1c];
	real yaw;
};
CHECK_SIZE(s_sky_model_view, 0x84);
CHECK_OFFSET(s_sky_model_view, render_model_index, 0x4);
CHECK_OFFSET(s_sky_model_view, scale, 0x14);
CHECK_OFFSET(s_sky_model_view, camera_position_scale, 0x18);
CHECK_OFFSET(s_sky_model_view, yaw, 0x80);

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

/* Turns g_camera_tumbling_axes about the camera's forward axis by 0.5 radians and about its up axis by 0.3
   radians for each unit of step, which is the elapsed time in seconds. */
void __stdcall camera_tumbling_axes_update(real step);

/* Gets each scroll speed from the change across its curve divided by its duration, using 1 for a zero
   duration. Missing curves give zero speed. The result is false if both are missing. */
bool __fastcall shader_get_scroll_speeds(long tag, long index, real *first, real *second);

/* Unpacks an instance's light and color and applies the settings' tint to them. */
void __fastcall placement_get_instance_colors(
	s_placement_tint_settings const *settings, byte const *data, color3f *light, color3f *color);

/* Unpacks only the requested parts of a flare. */
void __fastcall lens_flare_record_unpack(
	s_lens_flare_record const *record, long *tag, point3f *position, vector3f *direction, color3f *color,
	real *alpha, real *amount, real *scale);

/* Two to four views reduce detail and disable shadows, glow, placements and the two extra
   passes around the lights. */
void __fastcall render_set_split_screen_detail(long view_count);

/* Walks up from the object to the first biped and returns its fade clamped to 0 through 1, or 0 if absent. */
real __fastcall object_get_biped_transparency(long index);

/* Ends the transition and clears both its timing and its drawing state. */
void __fastcall screen_transition_reset(void);

/* Starts the screen transition now. index is 0 or the address of a progress value, from 0 to 1, that the
   transition follows. */
void __fastcall screen_transition_start(long index);

/* Draws the current sky's model, with its node matrices moved into the sky's space. When the kept matrices
   belong to a model with another number of nodes, they are marked as invalid and nothing is drawn. */
void __fastcall sky_model_render(void);

/* Builds the node matrices of the current sky's model in its default pose. */
void __fastcall sky_model_build_nodes(void);

/* Gets the scale of the current sky's model, or 1 when there is none. */
real __fastcall sky_get_scale(void);

/* Places a quad's corner, given as fractions b, inside its rectangle a (x0, x1, y0, y1) and turns the
   distance x into two depths from 0 to 16777215: out[2] in the depth buffer's scale, out[3] as a share
   of the far clip distance. */
void __fastcall screen_quad_get_vertex_position(real const *rectangle, real const *fractions, real *out, real distance);

/* Translates the pass setting stored in a shader into the number of a render mode. */
long __fastcall render_mode_from_shader_setting(long setting);

/* Gives the vertex declaration code of an element format. */
long __fastcall vertex_element_get_device_type(long format);

/* Gives the size in bytes of an element format. */
long __fastcall vertex_element_get_size(long format);

/* Unpacks a vector, each component from -1 to 1, out of three 4-bit fields. */
vector3f *__fastcall placement_unpack_up_vector(vector3f *out, dword packed);

/* Unpacks a vector, each component from -1 to 1, out of fields of 11, 11 and 10 bits. */
vector3f *__fastcall placement_unpack_direction(vector3f *out, dword packed);

/* Gets the node that a section of a render model is bound to, or -1 without a model. */
long __fastcall render_model_section_get_node(long element_index, long tag_index);

/* Finds the baked vertex colors of an instance of level geometry or, without is_instance, of a section of an
   object, and points them at the first vertex. Returns null if the resource has none. */
s_geometry_stream *__fastcall lightmap_get_vertex_color_stream(
	s_level_lightmap *lightmap, long index, bool is_instance, long section_index);

/* Limits each red, green and blue change to step before packing the color again. */
void __fastcall packed_color_approach(dword *current, dword const *target, real step);

/* Selects a scalar for the shader from constants, fog layers and sheets, lighting, fades, screen effects
   or the local player's interface. */
real __fastcall shader_input_get_scalar(long selector);

/* Queues a flare for a player's view. */
bool __fastcall lens_flare_queue_for_view(
	long tag, bool for_first_person, long kind, long owner_index, long flare_index, point3f const *position, vector3f const *direction,
	color3f const *color, real alpha, real amount, real scale);

/* Returns the opacity of an object and of its shadow, each from 0 to 255. */
void __fastcall object_get_distance_fades(long object_index, real distance, byte *object_opacity, byte *shadow_opacity);

/* Turns, scales and shifts matrices into the current sky's space, which partly follows the camera. */
bool __stdcall sky_transform_matrices(
	vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);

/* Moves an object's node matrices, taken relative to its position, into the current sky's space. */
bool __fastcall sky_object_transform_nodes(
	long object_index, long count, transform4x3f const *matrices, transform4x3f *out);

/* Mode 0 gives the corner position and mode 5 gives its plain coordinates. Modes 1 to 4 shift and scale
   texture coordinates and can pull them toward the center. An unavailable coordinate returns false. */
bool __stdcall screen_quad_get_vertex_attribute(
	long attribute, real const *rectangle, real const *coordinates, real *out, real const *parameters);

/* Draws elements only when the flare's combined attenuation is positive, even for flag 0x20. */
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record);

/* Projects the center and half sizes in pixels only for positive radius and positive clip-space z. */
bool __fastcall render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);

/* Checks the first 64 sky lights for flares and places each flare 1023.875 units from the camera. */
void __fastcall sky_queue_light_flares();

/* Collects the octree's cells that are near the camera and in view, for drawing the placed models. */
void __stdcall placement_octree_find_visible(byte const *tree, point3f const *center);

/* Divides each vector by its length clamped to [0.0001, 10]. */
void __fastcall vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step);

/* Resets every weather definition the map uses and sets the weather to full strength. */
void __fastcall weather_initialize(void);

/* Submits the widgets and attached effects of every object in the view's list. */
void __fastcall visible_objects_submit_attachments(short type, s_visible_lists_view const *state);

/* Queues placed models in visible octree cells with loaded geometry and a visible cluster and sphere. */
void __fastcall placement_submit_visible(void);

/* Sets the light's colors, constants, screen bounds and shader for the following passes. Uses the whole
   viewport if the projected sphere gives no usable overlap or there is no light record. */
void __fastcall light_begin_rendering(
	long light_index, s_light_frame_view *light_frame, s_light_shape_view *light_shape, s_light_projection_definition *light_definition,
	real unused_scale, bool casts_shadow, real light_strength);

/* Chooses detail from 0 (farthest) to 5 (nearest), using thresholds 10, 8, 6, 4, 2 and 0 by default. */
long __fastcall object_choose_detail_level(
	long object_index, real distance, real const *definition, real *fraction);

/* Blends the base scale toward width and height scales sampled at the sprite's position along the beam. */
void __fastcall beam_get_facing_stretch(
	byte const *definition, byte const *state, bool facing, real time, real cosine, real *strength,
	real *horizontal, real *vertical, real *out);

/* Draws one depth-sorted group for an object with an extra overlay shader, over a copy of the scene. */
void __stdcall overlay_object_render(void *payload);

/* Draws a batch of see-through objects that do not overlap on screen, over a copy of the scene. */
void __stdcall transparent_objects_render(void *payload);

/* Which passes a view gets. Other numbers would give a world without lights and shadows, but nothing asks for
   them. */
enum e_view_passes
{
	_view_passes_world = 1,
	/* no sky, fog layers and sheets, water, first-person models or screen effects */
	_view_passes_interface_scene = 2,
	_view_passes_none = 5,
};

/* Runs the view's passes from depth and lighting through weather and filters. passes is an e_view_passes, and the
   layer modes are e_depth_layer_mode. */
void __stdcall render_view_passes(
	long passes, bool draw_transparent, bool show_lens_flares, bool draw_bloom, long queue_layer_mode, long layer_mode,
	real split_distance);

extern real g_render_detail_scale;
extern long g_render_object_detail_level_limit;
extern byte g_render_placements_enabled;
extern real g_render_object_screen_size_scale;
extern byte g_lens_flare_depth_test_enabled;
extern s_saved_lens_flare_list g_lens_flare_glow_list;
extern s_octree_output g_placement_visible_cells[256];

#endif
