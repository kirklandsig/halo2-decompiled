/* Draws a view. Start with render_view_passes for the order of the passes. Other functions draw lights,
   object shadows, sky, weather, lens flares, small placed models and the screen transition, which is the
   animated picture of the loading screen.
   This header also covers detail and fades by distance, shader inputs, vertex formats and projection
   onto the screen. */

#ifndef RENDER_LIGHTS_SHADOWS_SKY_H
#define RENDER_LIGHTS_SHADOWS_SKY_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Selects the passes for a view. Unused values skip object shadows, ranked lights and decals. */
enum e_view_passes
{
	_view_passes_world = 1,
	/* no sky, water, lens flares, first-person models or screen effects, nor the scene's fog layers and sheets.
	   The weather still draws its own layers of fog and particles. */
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
struct s_placement_variant;
struct s_placement_instance;
struct color3f;
struct s_lens_flare_record;
union point3f;
union vector3f;
struct s_geometry_stream;
struct s_level_lightmap;
struct transform4x3f;
struct s_visibility_object_lists;
struct s_model_distance_settings;
struct s_light_shape_view;
struct s_light_frame_view;
struct s_light_projection_definition;
struct s_saved_lens_flare_list;
struct s_placement_visible_cell;

extern real g_render_detail_scale;
extern long g_render_object_detail_level_limit;
extern byte g_render_placements_enabled;
extern real g_render_object_screen_size_scale;
extern byte g_lens_flare_depth_test_enabled;
extern s_saved_lens_flare_list g_lens_flare_glow_list;
extern s_placement_visible_cell g_placement_visible_cells[k_placement_visible_cell_limit];

#if GAME_BUILD
/* For a single view the port can use the drawing rules of two or four views.
   Only the detail choice sees this count. The camera and viewport keep their full size. */
#ifdef PORT_SPLIT_SCREEN_DETAIL
extern "C" int __cdecl port_model_detail_views(int view_count) PORT_C_LABEL("port_model_detail_views");
#else
inline int port_model_detail_views(int view_count) { return view_count; }
#endif
#endif

/* Sets rendering detail and enables or disables passes according to the number of views.
   Two to four views reduce object detail and disable shadows, the bloom mask, placements and the
   two extra passes around the lights. */
void __fastcall render_set_split_screen_detail(long view_count);

/* Draws the passes selected by e_view_passes. queue_layer_mode selects the geometry to queue.
   layer_mode sets the depth range, selects shadow casters and controls which passes run.
   Both use e_depth_layer_mode. split_distance is in world units from the camera.
   draw_transparent_queue draws the sorted queue of transparent items. The transparent render mode runs without it.
   The renderer sets the depth range before checking for a transition or blackout. Either skips the
   scene. Otherwise _view_passes_none builds the queues and skips the scene passes. The renderer
   always marks the depth layer inactive. After a near or far layer it also restores the frame
   buffer as the main target and restores the full depth range. */
void __stdcall render_view_passes(
	long passes, bool draw_transparent_queue, bool show_lens_flares, bool draw_bloom,
	long queue_layer_mode, long layer_mode, real split_distance);

/* Ends the transition and clears both its timing and its drawing state. */
void __fastcall screen_transition_reset(void);

/* Starts a transition and clears its duration. Keep the real at progress_address readable until reset.
   Each draw clamps it to [0, 1] and smooths it. The transition stays active even at 1.
   A zero address selects timed progress, which stays at 0 because nothing sets a duration. */
void __fastcall screen_transition_start(long progress_address);

/* Turns g_camera_tumbling_axes about the camera's forward axis by 0.5 radians and about its up axis by 0.3
   radians for each unit of step, which is the elapsed time in seconds. Nothing else in the game uses the axes. */
void __stdcall camera_tumbling_axes_update(real step);

/* Resets the current section's weather tags and sets the weather to full strength. */
void __fastcall weather_initialize(void);

/* Caches the default pose if the view has a sky index and model. Otherwise keeps the old pose.
   The model must have at most 32 nodes. The renderer does not check this limit. */
void __fastcall sky_model_build_nodes(void);

/* Draws the current sky model with valid cached node matrices transformed into sky space.
   A node count mismatch saves the new count and stops drawing until sky_model_build_nodes
   rebuilds the cache. */
void __fastcall sky_model_render(void);

/* Gets the scale of the current sky's model, or 1 when there is none. */
real __fastcall sky_get_scale(void);

/* Transforms the matrices into sky space and returns true if the view names a sky and marks it as having a model.
   Adds offset to each position, then rotates, scales and shifts it. That sky's tag must be loaded.
   Without such a sky, returns false and leaves out untouched. */
bool __stdcall sky_transform_matrices(
	vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);

/* Transforms the object's node matrices into sky space and returns true if the view names a sky and marks it as
   having a model. Subtracts the object's position from each node position before applying the sky transform.
   That sky's tag must be loaded. Without such a sky, returns false and leaves out untouched. */
bool __fastcall sky_object_transform_nodes(
	long object_index, long count, transform4x3f const *matrices, transform4x3f *out);

/* Requests flares from the first 64 sky lights, each 1023.875 units from the camera.
   Requires a sky index, a model and valid cached nodes. Alpha is 1 minus the view's flat_amount, the combined
   opacity of the third fog layer and the plane fog.
   Nonpositive alpha skips the flares. */
void __fastcall sky_queue_light_flares();

/* Decodes a packed lens flare into whichever outputs are given. Flares that store scale
   (k_lens_flare_stores_scale_flag) give white and amount 1. Others give scale 1. Alpha and amount range
   from 0 to 1. */
void __fastcall lens_flare_record_unpack(
	s_lens_flare_record const *record, long *tag, point3f *position, vector3f *direction, color3f *color,
	real *alpha, real *amount, real *scale);

/* Queues a flare for the player's view and returns true if it gets the first slot that tracks
   visibility across frames, even if the second fails. kind is an e_visibility_slot_kind. owner_index is the
   place of the object, effect or light in its pool, or zero for the sky. flare_index identifies the flare of
   that source. A missing tag or nonpositive alpha skips the flare. The view, the for_first_person flag,
   strength and distance also determine eligibility. */
bool __fastcall lens_flare_queue_for_view(
	long tag, bool for_first_person, long kind, long owner_index, long flare_index, point3f const *position,
	vector3f const *direction, color3f const *color, real alpha, real amount, real scale);

/* Draws eligible flare elements at positive attenuation and always returns zero.
   context is the flare's s_visibility_slot. A failed required visibility test skips glow too.
   The renderer can save the flare for glow even at zero attenuation. */
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record);

/* Sets the light's colors, constants and screen bounds and draws its shader, if any, to a texture.
   For a game light, pass s_light_datum.frame as light_frame. The renderer reads the fades after it.
   With light_index NONE or no usable sphere overlap, the bounds cover the entire display,
   including other players' views. */
void __fastcall light_begin_rendering(
	long light_index, s_light_frame_view *light_frame, s_light_shape_view *light_shape,
	s_light_projection_definition *light_projection_tag, real unused_scale, bool casts_shadow, real light_strength);

/* Finds the baked vertex colors of an instance of level geometry or, without is_instance, of a section of an
   object. Returns the resource's own shared stream, with its offsets changed to the first vertex, or null
   if the resource has no colors. */
s_geometry_stream *__fastcall lightmap_get_vertex_color_stream(
	s_level_lightmap *lightmap, long index, bool is_instance, long section_index);

/* Walks up from the object to the first biped. Returns its camouflage strength clamped to 0 through 1, or zero if
   no biped is found. */
real __fastcall object_get_biped_transparency(long index);

/* Writes the opacity of an object and of its shadow, each from 0 to 255. distance is the distance from the
   camera multiplied by the camera's field of view ratio. */
void __fastcall object_get_distance_fades(long object_index, real distance, byte *object_opacity, byte *shadow_opacity);

/* Chooses detail from 0 (farthest) to 5 (nearest) using model distances or defaults.
   An adjacent previous level wins if it is nearer and the fraction is below 0.8, or if it is farther and the
   fraction is above 0.2. The fraction measures progress from far to near in the band selected by distance, even
   if the previous level wins. It ranges from 0 to 0.9999 and stays at 0.9999 at level 0 if the far limit
   is missing, equals the near limit or lies closer than the near limit. */
long __fastcall object_choose_detail_level(
	long object_index, real distance, s_model_distance_settings const *settings, real *fraction);

/* Returns the node that a section of a render model is bound to, or NONE without a render model. */
long __fastcall render_model_section_get_node(long section_index, long render_model_index);

/* Submits widgets for each listed object, its following siblings and their descendants.
   Only the group _render_queue_view, the camera view, also queues attached lens flares, sprite beams and liquids. */
void __fastcall visible_objects_submit_attachments(short group, s_visibility_object_lists const *lists);

/* Draws an object's overlay over a copy of the scene.
   A depth group lets the renderer sort an object and its attachments together for an overlay
   or camouflage. payload holds the index of the depth group and the flags of the entries to draw. */
void __stdcall overlay_object_render(void *payload);

/* Draws depth groups whose screen bounds do not overlap over a copy of the scene.
   The first group uses camouflage. The others can be of any type.
   payload holds the number of groups and then the index of each, one byte apiece. */
void __stdcall transparent_objects_render(void *payload);

/* Collects up to 256 octree leaves near the camera that pass the view tests for placed models.
   Writes them to g_placement_visible_cells and their number to g_placement_visible_node_count.
   Pass the camera position as center. */
void __stdcall placement_octree_find_visible(s_placement_table_view const *tree, point3f const *center);

/* Queues placed models, flat shapes and quads in visible octree cells.
   Each batch needs loaded geometry, a visible cluster and a visible bounding sphere within its draw distance. */
void __fastcall placement_submit_visible(void);

/* Unpacks the light and color of a placed model. Fades light toward gray and color
   toward white, then multiplies the color by the instance's mix of the two tints. */
void __fastcall placement_get_instance_colors(
	s_placement_variant const *settings, s_placement_instance const *instance, color3f *light, color3f *color);

/* Unpacks a vector, each component from -1 to 1, out of three 4-bit fields. */
vector3f *__fastcall placement_unpack_up_vector(vector3f *out, dword packed);

/* Unpacks a vector, each component from -1 to 1, out of fields of 11, 11 and 10 bits. */
vector3f *__fastcall placement_unpack_direction(vector3f *out, dword packed);

/* Returns whether the bitmap has either scroll curve. Each speed is the change in texture offset over one period
   divided by the period, using 1 for a zero period. Missing curves give zero speed. */
bool __fastcall shader_get_scroll_speeds(long tag, long bitmap_index, real *speed_u, real *speed_v);

/* Returns a shader input by its index in s_shader_pass_state.scalars.
   The caller must use an index from 0 through 42 except 1, 5 through 9, 11, 14 and 15.
   Inputs come from constants, fog layers and sheets, lighting, fades, screen effects or the local player's interface.
   Input 37 needs g_shader_input_context. It gives the first biped's camouflage strength
   up the object hierarchy, or zero without a biped.
   Input 23 gives combined ambient and primary brightness in [0, 1], or 1 without a context. */
real __fastcall shader_input_get_scalar(long selector);

/* Translates the pass setting stored in a shader into the number of a render mode (_render_mode_*). */
long __fastcall render_mode_from_shader_setting(long setting);

/* Gives the vertex declaration code of an e_vertex_element_format. */
long __fastcall vertex_element_get_device_type(long format);

/* Gives the size in bytes of an e_vertex_element_format. */
long __fastcall vertex_element_get_size(long format);

/* Interpolates x and y within rectangle (x0, x1, y0, y1) using the two fractions. Writes projected depth to
   out[2] and distance relative to the far plane to out[3], both scaled and clamped to 0 through 16777215. */
void __fastcall screen_quad_get_vertex_position(real const *rectangle, real const *fractions, real *out, real distance);

/* Returns true if it writes the requested attribute of a screen quad or grid vertex.
   parameters points to an s_screen_quad_parameters record passed as an array of reals.
   e_screen_quad_attribute selects the position, the coordinates of one of four textures or the plain
   coordinates. Texture coordinates are shifted and scaled and can be pulled toward the center.
   Returns false for an unknown attribute or a texture index at or above the texture count. */
bool __stdcall screen_quad_get_vertex_attribute(
	long attribute, real const *rectangle, real const *coordinates, real *out, real const *parameters);

/* Projects a sphere to the screen and returns true if the radius and the center's clip-space z are positive.
   Writes pixel x and y and two depths to screen, and pixel half-width and half-height to extent.
   Otherwise returns false without writing either array. */
bool __fastcall render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent);

/* Computes a sprite's width and height scales from its position and the angle between the beam and the view.
   The first sprite sets the stretch weight and, when possible, the beam's direction on screen for later sprites.
   Zero stretch count leaves all outputs unchanged. A null curve leaves the size scales unchanged.
   group_data points to an s_light_beam_group and request to an s_light_beam_request. */
void __fastcall beam_get_facing_stretch(
	byte const *group_data, byte const *request, bool is_first_sprite, real position, real absolute_view_cosine,
	real *stretch_weight, real *rotation_cosine, real *rotation_sine, real *size_scales);

/* Moves each red, green and blue component toward the target by at most step on a scale from 0 to 1.
   Packing rounds the resulting components to bytes and clears the alpha byte. */
void __fastcall packed_color_approach(dword *current, dword const *target, real step);

/* Turns current toward target and adjusts its length. Divides each vector by its length clamped to
   [0.0001, 10]. The turn is step times the arccosine of the resulting dot product.
   The clamped length changes by at most step. Above 10 the angle can differ from the true angle,
   and the actual length can change by more than step. If either length is at most 0.0001 or the
   dot product has magnitude 0.9999 or more, each component changes by at most step instead. */
void __fastcall vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step);

#endif
