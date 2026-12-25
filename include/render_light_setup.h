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
struct s_visibility_lists_flags_view;

/* Expands a cylinder centered at origin along a unit axis to enclose the bounding spheres of this object,
   its following siblings and their descendants. The outputs are the radius and half length. */
void __stdcall object_shadow_bounds_extend(
	long index, point3f const *origin, vector3f const *axis, real *radial, real *axial);

/* Projects a sphere to pixel bounds without flipping y as render_project_point_to_screen does. */
void __fastcall render_sphere_get_screen_bounds(
	point3f const *p, s_view const *view, s_camera const *camera, real radius, box2f *bounds);

/* Projects a point in camera space to pixels of rect, or of the view when rect is null, and tells whether
   it lies inside. A point behind the eye gives 0, 0 and false. */
bool __fastcall render_project_point_to_screen(
	s_camera const *camera, short_rectangle2d const *rect, vector3f const *v, point2f *out,
	s_view const *view);

/* Computes the screen displacement from a to a + d. */
bool __fastcall render_project_displacement(
	vector3f const *d, point3f const *a, s_camera const *camera, point2f const *scale, bool perspective,
	bool negate, point2f *out);

/* Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 is kept and gives
   0. */
real __fastcall vector3f_normalize_get_length(vector3f *v);

/* Gives the center and radius of the object's bounding sphere. out gets the bits of the radius, which is a
   real. */
void __fastcall object_center_and_radius(dword handle, point3f *position, long *out);

/* Sets or clears one of the flags that describe the light being drawn. */
void __fastcall light_pass_flag_set(long bit, bool value);

/* Models use shadow caster variants 0 and 1, level geometry uses 2 and first-person geometry casts no shadow. */
long __fastcall light_shadow_caster_pass_variant(bool is_first_person, bool is_model);

/* Selects a shadow receiver pass before the light adds color, or returns -1 to skip it. */
long __fastcall light_shadow_receiver_pass_variant(bool uses_secondary_color, bool allows_shadows, bool is_first_person);

/* Selects the color pass by light shape, shadow and second color. */
long __fastcall light_color_pass_variant(bool uses_secondary_color, bool allows_shadows);

/* Chooses the shader variant of the extra pass for a point light with a second color, or -1. */
long __fastcall light_second_color_pass_variant(bool uses_secondary_color);

/* Up to 16 objects can each have one marker around which the renderer draws a finer shadow. */
void __fastcall object_shadow_marker_set(long object_index, long marker_name, bool add, real radius);

/* Turns vector, in the plane of both, until it is perpendicular to axis, and scales it to length 1. The
   result is that of vector3f_normalize_get_length, 0 when the two are parallel. */
real __fastcall vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector);

void __fastcall light_mark_shadow_casters(
	long light_index, long light_tag_index, s_visibility_lists_flags_view *state, long parent_index, long root_index,
	bool is_spherical, bool *casts_shadow);

extern long g_object_shadow_marker_count;

#endif
