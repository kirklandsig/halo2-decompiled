/* Chooses which objects and parts of the level a light illuminates and which cast shadows.
   Selects the shaders for each pass and projects points, spheres and motion onto the screen. */

#ifndef RENDER_LIGHT_SETUP_H
#define RENDER_LIGHT_SETUP_H

#include "base_definitions.h"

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
	_shadow_receiver_object_in_full_map = 3,  /* the shadow of a single object, from the full shadow map */
	_shadow_receiver_object = 4,  /* the same, from the small shadow map */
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

union point3f;
union vector3f;
struct s_view;
struct s_camera;
struct box2f;
struct short_rectangle2d;
struct point2f;
struct s_visibility_object_lists;

extern long g_object_shadow_marker_count;

/* Grows the radius and half length of a cylinder centered at origin along a unit axis.
   Includes the object's bounding sphere, later siblings and their descendants. NONE does nothing. */
void __stdcall object_shadow_bounds_extend(
	long object_index, point3f const *origin, vector3f const *axis, real *radius, real *half_length);

/* Projects a world sphere to pixel bounds without reversing y. Tangents at camera depth 0.01
   or less leave that side unbounded. An entire sphere at or below that depth gives empty bounds. */
void __fastcall render_sphere_get_screen_bounds(
	point3f const *center, s_view const *view, s_camera const *camera, real radius, box2f *bounds);

/* Projects a point in camera space to pixels of bounds, or of the view when bounds is null, and tells
   whether it lies inside. A point behind the eye gives 0, 0 and false. */
bool __fastcall render_project_point_to_screen(
	s_camera const *camera, short_rectangle2d const *bounds, vector3f const *point, point2f *out,
	s_view const *view);

/* Projects motion onto the screen and returns true if the projection succeeds and produces
   nonzero screen motion. Otherwise it writes (0, 0) and returns false.
   A missing point means the origin. A missing camera or scale comes from the current view.
   In perspective, it tries the opposite motion if the endpoint is within 0.0001 of the eye plane.
   Only scale_and_negate applies scale and reverses the result. */
bool __fastcall render_project_displacement(
	vector3f const *displacement, point3f const *point, s_camera const *camera, point2f const *scale,
	bool perspective, bool scale_and_negate, point2f *out);

/* Sets or clears one of the flags that describe the light being drawn. bit is a _view_light_*_bit. */
void __fastcall light_pass_flag_set(long bit, bool enabled);

/* Selects the shader variant that draws geometry into the shadow map (_shadow_caster_*). First-person geometry gets
   NONE, since it casts no shadow. */
long __fastcall light_shadow_caster_pass_variant(bool for_first_person, bool is_model);

/* Selects the shader variant for geometry that receives a shadow (_shadow_receiver_*), or NONE to skip
   the pass. Omnidirectional lights skip it. A second color or first-person lighting can require a pass
   even without a shadow. */
long __fastcall light_shadow_receiver_pass_variant(
	bool uses_secondary_color, bool allows_shadows, bool for_first_person);

/* Selects the shader variant that adds the color of the light (_light_color_*). */
long __fastcall light_color_pass_variant(bool uses_secondary_color, bool allows_shadows);

/* Returns 0 if the light is omnidirectional, has a second color and the material uses it.
   Otherwise returns NONE to skip the pass. */
long __fastcall light_second_color_pass_variant(bool uses_secondary_color);

/* Sets one marker per object for finer shadows during cutscenes. radius is in world units.
   With add false, removes the object's entry regardless of marker_name. Ignores object_index
   NONE and rejects new objects when all 16 slots are in use. */
void __fastcall object_shadow_marker_set(long object_index, long marker_name, bool add, real radius);

/* Marks in lists what the light illuminates and what casts shadows, with the exceptions that the light's tag
   makes for level geometry, for objects and for its carrier. The carrier is parent_index, the object that
   the light hangs on, together with root_index, that object's topmost parent. If either index is NONE,
   the carrier's rules apply to all objects. A light with k_light_has_full_shadow_flag gets full shadow opacity
   when it reaches more than one cluster. The original tests the pointer casts_shadow instead of the flag.
   With a valid pointer, the flag stays unchanged and is_spherical has no effect. */
void __fastcall light_mark_shadow_casters(
	long light_index, long light_tag_index, s_visibility_object_lists *lists, long parent_index, long root_index,
	bool is_spherical, bool *casts_shadow);

#endif
