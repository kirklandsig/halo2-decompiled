/* Describes how the renderer projects a light onto the scene and compares depths in its shadow map, a picture
   of the depths seen from the light. Start at s_light_projection_definition for the light tag, whose flags come
   first below, and s_light_projection_constants for the values the shader receives. The functions at the end set
   up shadow passes, blending, vertex colors, material detail, texture sampling and the drawing of records sorted
   by depth. */

#ifndef RENDER_PASS_STATES_H
#define RENDER_PASS_STATES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "port_differences.h"

/* The scale argument of light_begin_rendering is unused for both world and first-person lights. */
#define k_unused_light_render_scale 1024.0f

/* Settings of a light tag: one value of its shadow_filter_mode, then its flags. The _bit names give the places
   of the flags that the code shifts down to 0 or 1. */
enum
{
	k_shadow_filter_mode_none = 2,  /* in shadow_filter_mode */

	_light_without_second_color_bit = 1,
	_light_in_first_person_bit = 5,
	_light_spares_carrier_bit = 11,
	_light_without_carrier_shadow_bit = 12,
	_light_treats_carrier_apart_bit = 13,
	_light_is_kept_from_fading_bit = 20,

	/* A light created by light_create_for_attachment is never lit with this flag, so it shows neither light nor
	   flare. Effect lights ignore this flag even when they follow an object. A placed light with it is created
	   only if it has a lens flare, and then starts enabled. */
	k_light_is_only_a_flare_flag = 1,
	k_light_without_second_color_flag = 1 << _light_without_second_color_bit,
	/* Sets shadow opacity to 1 if the light reaches more than one cluster, a region of the level. */
	k_light_has_full_shadow_flag = 4,
	k_light_casts_no_shadow_flag = 8,
	k_light_in_first_person_flag = 1 << _light_in_first_person_bit,  /* only for first-person attachments */
	k_light_in_third_person_flag = 0x40,  /* not for first-person attachments */
	k_light_ignores_camouflage_flag = 0x80,
	/* The light also shines in a multiplayer game that started with at least seven players, where others stay off. */
	k_light_is_always_enabled_flag = 0x100,
	k_light_in_small_views_flag = 0x400,  /* left out of every view except a _view_mode_small */
	/* The carrier includes the object the light hangs on and that object's topmost parent.
	   If either object index is NONE, the rule applies to all objects.
	   The next two flags exclude the carrier from lighting or shadows only with k_light_treats_carrier_apart_flag.
	   Without it, either flag restores both lighting and shadow casting for the carrier. */
	k_light_spares_carrier_flag = 1 << _light_spares_carrier_bit,
	k_light_without_carrier_shadow_flag = 1 << _light_without_carrier_shadow_bit,
	k_light_treats_carrier_apart_flag = 1 << _light_treats_carrier_apart_bit,
	/* Tries to move the center of the light's sphere into free space if its radius is positive, the light has
	   no cluster and it is not yet in the list of lights by cluster. The radius stays unchanged. */
	k_light_moves_into_free_space_flag = 0x8000,
	k_light_without_level_shadows_flag = 0x10000,
	k_light_without_object_shadows_flag = 0x20000,
	k_light_follows_camera_flag = 0x40000,  /* counts only together with k_light_in_first_person_flag */
	k_light_texture_is_screen_copy_flag = 0x80000,
	/* The light still fades with distance. It skips the usual fades for duplicate lights and excess lights.
	   Outside cutscenes, if the list exceeds the limit, ranking still sets new weapon lights outside the
	   reserved slots to zero strength. */
	k_light_is_kept_from_fading_flag = 1 << _light_is_kept_from_fading_bit,
	/* Of the colliding objects, the light reaches only machines and the biped or topmost parent that carries it.
	   The search leaves out the others and visibility_object_lists_add_light_carrier adds the carrier. */
	k_light_marks_its_carrier_flag = 0x400000,
	/* A shift right by this turns the flag above into k_visibility_query_only_colliding_machines_flag. */
	k_light_carrier_query_shift = 12,
};

/* Where the depth of a light's projection is measured from. Spheres must use _light_depth_from_light.
   Near-plane mode leaves a parallel light's depth row unchanged. Shadow maps use the far distance in both modes.
   During level changes a definition can hold 0, which counts as _light_depth_from_light. */
enum e_light_projection_mode
{
	_light_depth_from_near_plane = 1,  /* to the far plane */
	_light_depth_from_light = 2,  /* over the far distance, or over the radius of a sphere */
};

/* Gives the switch its projection mode. On the PC, it maps every value except _light_depth_from_near_plane
   to _light_depth_from_light. On the console, it passes the value through. The original tests only for
   _light_depth_from_near_plane. Another compiler may drop a mode without a case. */
#define LIGHT_DEPTH_MODE(mode) PORT_OR_CONSOLE( \
	(int)((mode) == _light_depth_from_near_plane ? _light_depth_from_near_plane : _light_depth_from_light), mode)

/* How a drawn color joins the color in the target. The tables of render_state_set_blend_mode
   (src/rendering/render_pass_states.cpp) hold the factors and the operation of each mode. */
enum e_render_blend_mode
{
	_blend_mode_alpha = 0,
	_blend_mode_multiply,
	_blend_mode_double_multiply,  /* twice the product */
	_blend_mode_add,
	_blend_mode_subtract,  /* the target minus the drawn color */
	_blend_mode_minimum,
	_blend_mode_maximum,
	_blend_mode_premultiplied_alpha,  /* the red, green and blue values are already multiplied by alpha */
	_blend_mode_constant_color,  /* The device's blend color, instead of alpha, is the share of the drawn color. */
	_blend_mode_inverse_constant_color,  /* The blend color is the share of the target. */
	_blend_mode_off,  /* the drawn color replaces the target */
	/* The tables have 12 entries for the 11 modes above. The last two are placeholders. _blend_mode_off skips the
	   lookup, and no mode is named for entry 11. */
	k_blend_mode_table_count = 12,
};

/* A material's detail level picks the factor for its size on the screen, by which material_choose_detail_pass
   chooses one of the material's groups of passes. Levels 0 to 4 have no name, only a factor in
   material_detail_update_scales. */
enum e_material_detail_level
{
	_material_detail_always_best = 5,  /* the first group at any size */
	_material_detail_cutscene = 6,  /* counts twice as large during a cutscene */
	k_material_detail_level_count = 7,
};

/* Offsets in reals of the rows in g_shadow_map_vertex_constants, then the number of rows and their width.
   light_shadow_set_constants fills them in. */
enum
{
	k_shadow_row_depth = 0,  /* the depth along the light, from 0 to 1 */
	k_shadow_row_light_direction = 4,  /* reversed */
	k_shadow_row_map_size = 8,  /* the width, the height and the range of depths */
	k_shadow_row_border = 12,  /* one half plus and minus the border's size, so both are one half without a border */
	k_shadow_row_light_plane = 16,  /* a plane just in front of the light that faces back toward it */
	/* Depth runs from 0 at the tag's near distance to 1 at its far distance. If the far distance does not
	   exceed the near distance, depth reaches 1 after 0.001 world units instead. */
	k_shadow_row_near_and_far = 20,
	k_shadow_row_projection = 24,  /* two rows, the projection of the light's texture */
	k_shadow_row_window = 32,  /* the scale and offset that stretch part of the light's picture over the whole map */
	k_shadow_row_count = 9,
	k_shadow_row_width = 4,
};

/* The size of a spherical light (_light_kind_sphere, type 0), which shines in all directions.
   light_shape_compute_extents scales both radii by the radius_scale in the light's s_light_frame. */
struct s_light_sphere_shape
{
	byte unused[4];
	real primary_color_radius;
	real secondary_color_radius;
	real radius;  /* larger of the two scaled radii, in world units */
};

/* The size of a light of any other type, which shines along a direction. */
struct s_light_cone_shape
{
	byte unused[4];
	vector3f direction;  /* one step advances one unit along the light's forward axis */
	real distance;  /* forward distance to the endpoint, or 1 if that distance is too small or negative */
	real slope_x;  /* the tangent of half the cone angle, or 0 for parallel sides */
	real slope_y;  /* slope_x times aspect */
	real aspect;  /* includes the proportions of the projected bitmap */
	real width;  /* at the light, in world units */
	real height;
	real near_distance;  /* world units */
	real far_distance;  /* world units */
};

/* The start of s_light_shape as the renderer reads it. For a sphere, the places of cone_width and aspect hold its
   two unscaled radii. The scaled sizes at the end are sphere_render for spheres and cone_render for all other kinds. */
struct s_light_shape_view
{
	union
	{
		long kind;  /* e_light_kind (light_datum.h) */
		short kind_low;
	};
	real cone_width;  /* width at the light in world units */
	real aspect;  /* height divided by width before adjustment for the projected bitmap */
	real cone_angle;  /* radians */
	real near_distance;  /* multiplied by radius_scale in s_light_frame to get the distances in cone_render */
	real far_distance;
	bool ready;  /* light_shape_compute_extents has filled in the rest */
	byte unknown19[3];
	vector3f right;
	real origin_offset;  /* how far origin lies behind the light, in world units */
	point3f origin;
	union
	{
		s_light_sphere_shape sphere_render;
		s_light_cone_shape cone_render;
	};
};

/* Where a light is and which way it points, as the renderer reads it. Each texture offset adds a multiple of
   the depth axis to the corresponding texture axis. For a game light this spans s_light_frame and the following
   fields of s_light_datum through texture_offsets. The shadow light, with which object_shadow_render draws the
   shadow of an object, supplies its own frame. */
struct s_light_frame_view
{
	point3f position;
	point3f endpoint;
	/* The distance in world units from position to map_entry_point. For a placed light, a search samples points from
	   position toward endpoint. map_entry_point is the first one inside a cluster, a region of the level. A miss
	   leaves both fields unchanged. */
	real clip_distance;
	point3f map_entry_point;
	vector3f forward;
	vector3f up;
	real radius_scale;
	byte unknown44[0x6c - 0x44];  /* for a game light, camouflage_fade through intensity in s_light_datum */
	real texture_offset_u;
	real texture_offset_v;
};

/* The light tag as the renderer reads it. A first-person light with k_light_follows_camera_flag
   follows the camera and sways with its position. */
struct s_light_projection_definition
{
	union
	{
		dword flags;
		byte flags_low;
	};
	short kind;  /* e_light_kind */
	byte unknown06[2];
	/* The light's radii and distances are scaled by first_radius_scale while its fraction is 0 and by
	   second_radius_scale when it is 1, with a blend of both in between. */
	real first_radius_scale;
	real second_radius_scale;
	real shadow_size_bias;  /* a higher value makes the shadow map larger, up to its limit */
	/* Mode 0 adds a border when shadow_filter_fade is positive. k_shadow_filter_mode_none turns off ordinary
	   shadow filtering. Fitting the map to a marked object enables filtering regardless of this setting. */
	short shadow_filter_mode;
	byte unknown16[2];
	real primary_color_radius;
	real secondary_color_radius;
	real cone_width;
	real aspect;
	real cone_angle;  /* radians */
	real near_distance;  /* world units */
	real far_distance;  /* world units */
	byte unknown34[0x48];  /* includes the color and intensity ranges in s_light_settings */
	long bitmap_index;  /* the tag of the bitmap that the light projects */
	short shader_switch_3;  /* values of switches 2 and 3 of the shader inputs (shader_external_index_get) */
	byte unknown82[8];
	short shader_switch_2;
	byte unknown8c[2];
	short projection_mode;  /* e_light_projection_mode */
	byte unknown90[0x4c];  /* includes the flare, beam, fades and animation in s_light_settings */
	dword shader_tag;  /* The type code of the tag in shader_index. Only _tag_code_shader lets the shader draw. */
	/* The tag of a shader that draws the light's texture into _render_target_shader_texture. NONE or 0 draws none.
	   With 0, a nonspherical light still uses that target unless it requests the screen copy or a light shader
	   is being drawn. */
	long shader_index;
};

CHECK_SIZE(s_light_sphere_shape, 0x10);
CHECK_SIZE(s_light_cone_shape, 0x30);
CHECK_SIZE(s_light_shape_view, 0x68);
CHECK_OFFSET(s_light_shape_view, kind_low, 0);
CHECK_OFFSET(s_light_shape_view, cone_width, 4);
CHECK_OFFSET(s_light_shape_view, aspect, 8);
CHECK_OFFSET(s_light_shape_view, cone_angle, 0xc);
CHECK_OFFSET(s_light_shape_view, origin_offset, 0x28);
CHECK_OFFSET(s_light_shape_view, cone_render.far_distance, 0x64);
CHECK_SIZE(s_light_frame_view, 0x74);
CHECK_OFFSET(s_light_frame_view, position, 0);
CHECK_OFFSET(s_light_frame_view, forward, 0x28);
CHECK_OFFSET(s_light_frame_view, texture_offset_u, 0x6c);
CHECK_SIZE(s_light_projection_definition, 0xe4);
CHECK_OFFSET(s_light_projection_definition, flags_low, 0);
CHECK_OFFSET(s_light_projection_definition, kind, 4);
CHECK_OFFSET(s_light_projection_definition, shadow_size_bias, 0x10);
CHECK_OFFSET(s_light_projection_definition, shadow_filter_mode, 0x14);
CHECK_OFFSET(s_light_projection_definition, near_distance, 0x2c);
CHECK_OFFSET(s_light_projection_definition, far_distance, 0x30);
CHECK_OFFSET(s_light_projection_definition, bitmap_index, 0x7c);
CHECK_OFFSET(s_light_projection_definition, shader_switch_3, 0x80);
CHECK_OFFSET(s_light_projection_definition, shader_switch_2, 0x8a);
CHECK_OFFSET(s_light_projection_definition, projection_mode, 0x8e);
CHECK_OFFSET(s_light_projection_definition, shader_tag, 0xdc);
CHECK_OFFSET(s_light_projection_definition, shader_index, 0xe0);

/* One row of a light's projection, an axis in i, j and k with its bias in l. light_build_projection_constants
   saves both texture rows in this form before it applies the texture offsets. */
struct vector4f
{
	real i;
	real j;
	real k;
	real l;
};

/* The light constants kept in g_shader_input_state. An axis and its bias make a plane equation that
   turns a position into a texture coordinate, a depth or a falloff. */
struct s_light_projection_constants
{
	point3f origin;
	real origin_w;
	point3f origin_copy;
	byte unknown1c[4];
	vector3f texture_u_axis;
	real texture_u_bias;
	vector3f texture_v_axis;
	real texture_v_bias;
	vector3f depth_axis;
	real depth_bias;
	vector3f falloff_axis;  /* the fade close to the light */
	real falloff_bias;
	real primary_red;
	real primary_green;
	real primary_blue;
	real primary_color_padding;  /* fills up the row of four numbers */
	real secondary_red;
	real secondary_green;
	real secondary_blue;
};

/* The flags of texture_stage_set_sampler_flags */
enum
{
	k_sampler_border_flag = 1,  /* the border color around the bitmap instead of repeating it */
	k_sampler_point_filter_flag = 2,  /* the nearest pixel instead of a blend of its neighbors */
};

/* The cull mode for ordinary geometry in the current view, which decides the faces that are left out. */
extern dword g_render_cull_mode;

/* The rows named by k_shadow_row_depth to k_shadow_row_window, for drawing into the shadow map and comparing with it */
extern real g_shadow_map_vertex_constants[k_shadow_row_count * k_shadow_row_width];

/* The factor of each detail level, set by material_detail_update_scales */
extern real g_material_detail_scales[k_material_detail_level_count];

/* Selects the main render target and turns on stippling before drawing the records sorted by depth.
   Stippling represents opacity by drawing a pattern of pixels. The processor also writes back its
   cache if requested. */
void __fastcall sorted_records_draw_begin(void);

/* Sets source, destination and operation of alpha blending for a blend mode, or turns it off. */
void __fastcall render_state_set_blend_mode(short mode);

/* Writes the color of the vertices that follow, given as alpha, red, green, blue. */
void __fastcall immediate_vertex_set_color(real const *color);

/* Stretches the part of the light's picture inside window over the full 512 by 512 shadow map and enables
   filtering. This gives a finer shadow on one object that a script has marked with object_shadow_marker_set.
   bounds covers the whole picture. Both rectangles supply two x limits followed by two y limits. */
void __fastcall shadow_map_fit_window(real const *window, real const *bounds);

/* Sets the polygon offset for the shadow map, which pushes the depths back a little so that a lit surface does not
   shadow itself. Object shadows clamp depths outside the range to its ends. Other shadows discard them.
   The multisample mode it sets counts for the back buffer only, not for the map. */
void __fastcall shadow_map_states_begin(void);

/* Restores depth clipping, clears depth bias and disables multisampling and polygon offset.
   The offset and slope values stay set. */
void __fastcall shadow_map_states_end(void);

/* Sets the shadow comparison, depth clip and culling for drawing surfaces lit through the shadow map. */
void __fastcall shadow_compare_states_begin(void);

/* Turns the shadow comparison off again and lets all color channels be written. */
void __fastcall shadow_compare_states_end(void);

/* Sets the factors that material_choose_detail_pass uses to scale screen size as a fraction of view height.
   Levels 0 through 4 multiply that fraction by 1, 0, 0, 2 and 4. _material_detail_always_best skips the comparison.
   _material_detail_cutscene doubles the fraction during cutscenes. The view's detail override doubles screen size. */
void __fastcall material_detail_update_scales(void);

/* Sets how a texture stage samples its bitmap. Without k_sampler_border_flag the bitmap repeats.
   Without k_sampler_point_filter_flag the sampler blends neighboring pixels and blends between
   mipmaps, the smaller copies of the bitmap. Sets four sampling controls to zero. Mipmap bias
   shifts the choice of mipmap, and the maximum level limits that choice. Maximum anisotropy
   limits how much filtering can differ between directions. Color sign controls which color
   channels use signed values. Turns off alpha kill, which discards pixels whose texture has
   zero alpha. */
void __fastcall texture_stage_set_sampler_flags(short stage, byte flags);

/* Requests a flat (two-dimensional) bitmap for a texture stage and sets the stage's sampler. Returns true, with the
   sampler unchanged, if the request yields no texture. Otherwise returns false, even for a missing bitmap.
   A nonnegative index wraps at the bitmap count. An empty group or a ready bitmap of another type selects default
   flat bitmap 1 if available. A tag of NONE selects the round spot of the render globals, without a type check or
   fallback. */
bool __fastcall texture_stage_set_bitmap(long tag, short stage, short index, byte flags);

#endif
