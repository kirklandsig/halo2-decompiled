/* Light and shadow projection and the vector operations used to set them up. */

#ifndef RENDER_LIGHT_SETUP_H
#define RENDER_LIGHT_SETUP_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_view;
struct s_camera;
struct box2f;
struct short_rectangle2d;
struct point2f;
struct s_visibility_object_lists;

/* Expands a cylinder centered at origin along a unit axis to enclose the bounding spheres of this object,
   its following siblings and their descendants. The outputs are the radius and half length. */
void __stdcall object_shadow_bounds_extend(
	long index, point3f const *origin, vector3f const *axis, real *radial, real *axial);

/* Projects a sphere to pixel bounds without flipping y as render_project_point_to_screen does. */
void __fastcall render_sphere_get_screen_bounds(
	point3f const *center, s_view const *view, s_camera const *camera, real radius, box2f *bounds);

/* Projects a point in camera space to pixels of bounds, or of the view when bounds is null, and tells
   whether it lies inside. A point behind the eye gives 0, 0 and false. */
bool __fastcall render_project_point_to_screen(
	s_camera const *camera, short_rectangle2d const *bounds, vector3f const *point, point2f *out,
	s_view const *view);

/* Computes how far a point moves on the screen when it moves by displacement. */
bool __fastcall render_project_displacement(
	vector3f const *displacement, point3f const *point, s_camera const *camera, point2f const *scale,
	bool perspective, bool negate, point2f *out);

/* Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 is kept and gives
   0. */
real __fastcall vector3f_normalize_get_length(vector3f *v);

/* Sets or clears one of the flags that describe the light being drawn. */
void __fastcall light_pass_flag_set(long bit, bool value);

/* The shader variants of _render_mode_shadow_casters */
enum
{
	_shadow_caster_model_alone = 0,  /* the only object in the small shadow map */
	_shadow_caster_model = 1,
	_shadow_caster_level = 2,
};

/* The shader variants of _render_mode_shadow_receivers */
enum
{
	_shadow_receiver_unfiltered = 0,
	_shadow_receiver_filtered = 1,
	_shadow_receiver_no_shadow = 2,  /* also when only the second color needs the pass */
	_shadow_receiver_object_in_full_map = 3,  /* the shadow of a single object */
	_shadow_receiver_object = 4,
	_shadow_receiver_marked_object = 6,  /* the finer shadow round an object marker */
};

/* The shader variants of _render_mode_light_color */
enum
{
	_light_color_two_colors = 0,
	_light_color_omnidirectional = 1,
	_light_color_with_shadow = 2,
	_light_color_plain = 3,
	_light_color_in_first_person = 4,
};

/* Selects the shader variant that draws geometry into the shadow map (_shadow_caster_*). First-person geometry gets
   NONE, since it casts no shadow. */
long __fastcall light_shadow_caster_pass_variant(bool for_first_person, bool is_model);

/* Selects the shader variant that draws the shadow before the light adds its color (_shadow_receiver_*), or NONE. */
long __fastcall light_shadow_receiver_pass_variant(bool uses_secondary_color, bool allows_shadows, bool for_first_person);

/* Selects the shader variant that adds the color of the light (_light_color_*). */
long __fastcall light_color_pass_variant(bool uses_secondary_color, bool allows_shadows);

/* Gives 0, the only shader variant of the extra pass for the second color of a light that shines to all sides, or
   NONE for other lights. */
long __fastcall light_second_color_pass_variant(bool uses_secondary_color);

/* Up to 16 objects can each have one marker around which the renderer draws a finer shadow. */
void __fastcall object_shadow_marker_set(long object_index, long marker_name, bool add, real radius);

/* Turns vector, in the plane of both, until it is perpendicular to axis, and scales it to length 1. The
   result is that of vector3f_normalize_get_length, 0 when the two are parallel. */
real __fastcall vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector);

/* Marks which of the things that a light found it lights and which cast a shadow, as its definition says. */
void __fastcall light_mark_shadow_casters(
	long light_index, long light_tag_index, s_visibility_object_lists *state, long parent_index, long root_index,
	bool is_spherical, bool *casts_shadow);

extern long g_object_shadow_marker_count;

#endif
