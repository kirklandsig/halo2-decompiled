// @flags /O2 /Ob1 /Gr /arch:SSE
/* Prepares the drawing of lights and shadows: which geometry a light reaches and which of it casts a shadow,
   which shader variant each light pass uses and which objects get a finer shadow. Also projects points,
   spheres and displacements to the screen. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "reset_storage.h"
#include <math.h>
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_split.h"

#include "object_shadow_markers.h"
#include "projection_storage.h"
#include "dynamic_lights.h"

#define k_real_epsilon 0.0001f
#define k_real_max 3.4028234663852886e+38f

struct s_object_hierarchy_bounds_view
{
	byte unknown00[0xc];
	long child;
	long next;
	byte unknown14[0x1c];
	point3f center;
	real radius;
};

struct s_object_hierarchy_header_view
{
	byte unknown00[8];
	s_object_hierarchy_bounds_view *object;
};

PRIVATE inline real bounds_vector_length(vector3f const *vector)
{
	return (real)sqrt(vector->k * vector->k + vector->j * vector->j + vector->i * vector->i);
}

// Expands a cylinder centered at origin along a unit axis to enclose the bounding spheres of this object,
// its following siblings and their descendants. The outputs are the radius and half length.
// @retail 0x31f50
void __stdcall object_shadow_bounds_extend(long index, point3f const *origin, vector3f const *axis, real *radial, real *axial)
{
	if (index != NONE)
	{
		s_object_hierarchy_bounds_view *object = ((s_object_hierarchy_header_view *)g_object_headers->data)[index & 0xffff].object;
		vector3f perpendicular;
		vector3f parallel;
		vector3f delta;

		vector3d_from_points3d(origin, &object->center, &delta);
		vector3f_split_by_normal(&delta, axis, &perpendicular, &parallel);

		real width = bounds_vector_length(&perpendicular);
		real length = bounds_vector_length(&parallel);
		if (object->radius + width > *radial)
			*radial = object->radius + width;
		if (object->radius + length > *axial)
			*axial = object->radius + length;
		if (object->child != NONE)
			object_shadow_bounds_extend(object->child, origin, axis, radial, axial);
		if (object->next != NONE)
			object_shadow_bounds_extend(object->next, origin, axis, radial, axial);
	}
}

/* A flag of the light that is drawn: 0 it shines to all sides, 1 it has a second color, 2 it casts a shadow,
   3 the shadow is filtered, 4 (with 5 clear) it is the simple shadow of an object, 5 it is the shadow of a
   light, 6 it is the finer shadow of a marked object. */
#define BIT(n) ((bool)((g_render_view_storage.flags >> (n)) & 1))
long g_object_shadow_marker_count;

/* Scales the vector and turns it into the camera's axes; the camera's position is left out. */
__inline void transform_vector(s_camera const *camera, vector3f const *v, vector3f *out)
{
	real x = v->i, y = v->j, z = v->k;
	if (camera->scale != 1.f)
	{
		x = camera->scale * x;
		y = camera->scale * y;
		z = camera->scale * z;
	}
	out->i = camera->right.i * x + camera->up.i * y + camera->forward.i * z;
	out->j = camera->right.j * x + camera->up.j * y + camera->forward.j * z;
	out->k = camera->right.k * x + camera->up.k * y + camera->forward.k * z;
}

/* Projects a sphere to pixel bounds without flipping y as render_project_point_to_screen does.
   A tangent point at camera depth 0.01 or less leaves that side unbounded. If the entire sphere
   lies at or below that depth, the bounds are empty (each minimum exceeds its maximum). */
// @retail 0x30290
void render_sphere_get_screen_bounds(point3f const *p, s_view const *view, s_camera const *camera, real radius, box2f *bounds)
{
	/* Read through its address to match the original's code. */
	real const *radius_home = &radius;
	real const &radius_value = *radius_home;
	vector3f delta;
	vector3d_from_points3d(&view->position, p, &delta);
	transform_vector(camera, &delta, &delta);
	real cy = delta.j;
	real cz = delta.k * -1.f;

	if (cz + radius_value > 0.01f)
	{
		real m78 = camera->projection_scale_x;
		real m98 = camera->projection_offset_x;
		real m8c = camera->projection_scale_y;
		real m9c = camera->projection_offset_y;
		box2f half;
		half.x0 = view->bounds.left * 0.5f;
		half.y0 = view->bounds.top * 0.5f;
		half.x1 = view->bounds.right * 0.5f;
		half.y1 = view->bounds.bottom * 0.5f;

		real xz = delta.i * delta.i + cz * cz;
		real r2 = radius_value * radius_value;
		real disc = xz - r2;
		if (disc > k_real_epsilon)
		{
			real root = (real)sqrt(disc);
			real k = radius_value / xz;
			real za = cz - (cz * radius_value + root * delta.i) * k;
			real xb = delta.i - (delta.i * radius_value - root * cz) * k;
			real zb = cz - (cz * radius_value - root * delta.i) * k;
			if (za > 0.01f)
			{
				real xa = delta.i - (delta.i * radius_value + root * cz) * k;
				real n = xa / za * m78 + m98;
				bounds->x0 = (1.f - n) * half.x0 + (n + 1.f) * half.x1;
			}
			else
				bounds->x0 = -k_real_max;
			if (zb > 0.01f)
			{
				real n = xb / zb * m78 + m98;
				bounds->x1 = (1.f - n) * half.x0 + (n + 1.f) * half.x1;
			}
			else
				bounds->x1 = k_real_max;
		}
		else
		{
			bounds->x0 = -k_real_max;
			bounds->x1 = k_real_max;
		}

		real yz = cy * cy + cz * cz;
		real disc2 = yz - r2;
		if (disc2 > k_real_epsilon)
		{
			real root = (real)sqrt(disc2);
			real k = radius_value / yz;
			real za = cz - (cz * radius_value + root * cy) * k;
			real yb = cy - (cy * radius_value - root * cz) * k;
			real zb = cz - (cz * radius_value - root * cy) * k;
			if (za > 0.01f)
			{
				real ya = cy - (cy * radius_value + root * cz) * k;
				real n = ya / za * m8c + m9c;
				bounds->y0 = (1.f - n) * half.y0 + (n + 1.f) * half.y1;
			}
			else
				bounds->y0 = -k_real_max;
			if (zb > 0.01f)
			{
				real n = yb / zb * m8c + m9c;
				bounds->y1 = (1.f - n) * half.y0 + (n + 1.f) * half.y1;
			}
			else
				bounds->y1 = k_real_max;
		}
		else
		{
			bounds->y0 = -k_real_max;
			bounds->y1 = k_real_max;
		}
	}
	else
	{
		bounds->x0 = k_real_max;
		bounds->x1 = -k_real_max;
		bounds->y0 = k_real_max;
		bounds->y1 = -k_real_max;
	}
}

// Projects a point in camera space to pixels of rect, or of the view when rect is null, and tells whether it
// lies inside. A point behind the eye gives 0, 0 and false.
// @retail 0x30710
bool render_project_point_to_screen(s_camera const *camera, short_rectangle2d const *rect, vector3f const *v, point2f *out, s_view const *view)
{
	bool result = false;
	if (!rect)
		rect = &view->bounds;
	if (v->k < 0.f)
	{
		real width = (real)(rect->right - rect->left);
		real height = (real)(rect->bottom - rect->top);
		real inv = -1.f / v->k;
		out->x = (camera->projection_scale_x * v->i + camera->projection_offset_x * v->k) * inv;
		out->y = 0.f - (camera->projection_scale_y * v->j + camera->projection_offset_y * v->k) * inv;
		if (out->x >= -1.f && 1.f >= out->x && out->y >= -1.f && 1.f >= out->y)
			result = true;
		real scaled_x = (out->x + 1.f) * 0.5f;
		out->x = scaled_x * width + (real)rect->left;
		real scaled_y = (out->y + 1.f) * 0.5f;
		out->y = scaled_y * height + (real)rect->top;
	}
	else
	{
		out->x = 0.f;
		out->y = 0.f;
	}
	return result;
}

/* Like transform_vector, with the camera's position added. */
__inline void transform_point(s_camera const *camera, point3f const *p, point3f *out)
{
	real x = p->x, y = p->y, z = p->z;
	if (camera->scale != 1.f)
	{
		x = camera->scale * x;
		y = camera->scale * y;
		z = camera->scale * z;
	}
	out->x = camera->right.i * x + camera->up.i * y + camera->forward.i * z + camera->position.x;
	out->y = camera->right.j * x + camera->up.j * y + camera->forward.j * z + camera->position.y;
	out->z = camera->right.k * x + camera->up.k * y + camera->forward.k * z + camera->position.z;
}

/* Computes the screen displacement from a to a + d. In perspective, it tries a - d if a + d is
   within 0.0001 of the eye plane. Only negate applies scale and reverses the result.
   Returns false if the projection fails or the displacement on screen is zero. */
// @retail 0x30830
bool render_project_displacement(vector3f const *d, point3f const *a, s_camera const *camera, point2f const *scale, bool perspective, bool negate, point2f *out)
{
	real inv_a = 0.f;
	real inv_b = 0.f;
	if (!a)
		a = g_real_math_origin3d;
	if (!camera)
		camera = &g_render_view_storage.projection.camera;
	if (!scale)
		scale = &g_render_view_storage.projection.scale;

	point3f b;
	vector3f_add_scaled((vector3f const *)a, d, 1.f, (vector3f *)&b);

	point3f view[2];
	transform_point(camera, a, &view[0]);
	transform_point(camera, &b, &view[1]);

	if (perspective)
	{
		if (fabs(view[1].z) < k_real_epsilon)
		{
			vector3f_add_scaled((vector3f const *)a, d, -1.f, (vector3f *)&b);
			transform_point(camera, &b, &view[1]);
		}
		if (!(fabs(view[0].z) < k_real_epsilon))
			inv_a = 1.f / view[0].z;
		if (!(fabs(view[1].z) < k_real_epsilon))
			inv_b = 1.f / view[1].z;
	}
	else
	{
		inv_a = 1.f;
		inv_b = 1.f;
	}

	bool valid = inv_a != 0.f && inv_b != 0.f;
	point2f delta;
	if (valid)
	{
		delta.x = view[1].x * inv_b - view[0].x * inv_a;
		delta.y = view[1].y * inv_b - view[0].y * inv_a;
		if (negate)
		{
			delta.x = 0.f - scale->x * delta.x;
			delta.y = 0.f - scale->y * delta.y;
		}
		out->x = delta.x;
		out->y = delta.y;
	}
	else
	{
		out->x = 0.f;
		out->y = 0.f;
	}
	return valid && (delta.x != 0.f || delta.y != 0.f);
}

__declspec(noinline) real vector3f_normalize_get_length(vector3f *v);

// Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 is kept and gives 0.
// Declared first and then defined inline to match the original's code.
// @retail 0x30bf0
inline real vector3f_normalize_get_length(vector3f *v)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	if (!(fabs(m) < k_real_epsilon))
	{
		real inv = 1.f / m;
		v->i = v->i * inv;
		v->j = inv * v->j;
		v->k = inv * v->k;
		return m;
	}
	return 0.f;
}

// Gives the center and radius of the object's bounding sphere. out gets the bits of the radius, which is a
// real.
// @retail 0x30c60
void object_center_and_radius(dword handle, point3f *position, long *out)
{
	s_obj *obj = ((s_obj_array *)g_object_headers->data)->elements[handle & 0xffff].obj;
	*position = obj->position;
	*out = obj->bounds_radius;
}

// Sets or clears one of the flags that describe the light being drawn.
// @retail 0x30ca0
void light_pass_flag_set(long bit, bool value)
{
	if (value)
		g_render_view_storage.flags |= 1 << bit;
	else
		g_render_view_storage.flags &= ~(1 << bit);
}

// Models use shadow caster variants 0 and 1, level geometry uses 2 and first-person geometry casts no shadow.
// @retail 0x30cd0
long light_shadow_caster_pass_variant(bool is_first_person, bool is_model)
{
	if (is_first_person)
		return -1;
	if (is_model)
	{
				if (BIT(4) && !BIT(5))
			return 0;
		return 1;
	}
	return 2;
}

// Selects a shadow receiver pass before the light adds color, or returns -1 to skip it.
// @retail 0x30d10
long light_shadow_receiver_pass_variant(bool uses_secondary_color, bool allows_shadows, bool is_first_person)
{
	if (BIT(0)) return NONE;
	if (*g_reset_storage.light_definition & 0x20) return 2;
	if (!BIT(2) || !allows_shadows)
	{
		if (BIT(1) && uses_secondary_color) return 2;
		return NONE;
	}
	if (is_first_person) return 2;
	if (BIT(6)) return 6;
	if (BIT(4)) return BIT(5) ? 3 : 4;
	dword bit;
	switch ((byte)(g_render_view_storage.flags >> 3) & 1)
	{
	case 0: bit = 0; break;
	default: bit = 1; break;
	}
	return (long)bit;
}

// Selects the color pass by light shape, shadow and second color.
// @retail 0x30da0
long light_color_pass_variant(bool uses_secondary_color, bool allows_shadows)
{
	if (BIT(0))
		return 1;
	if (*g_reset_storage.light_definition & 0x20)
		return 4;
	if (BIT(1) && uses_secondary_color)
		return 0;
	if (BIT(2) && allows_shadows)
		return 2;
	return 3;
}

// Chooses the shader variant of the extra pass for a point light with a second color, or -1.
// @retail 0x30e00
long light_second_color_pass_variant(bool uses_secondary_color)
{
		if (BIT(0) && BIT(1) && uses_secondary_color)
		return 0;
	return -1;
}

// Up to 16 objects can each have one marker around which the renderer draws a finer shadow.
// @retail 0x30e30
void object_shadow_marker_set(long object_index, long marker_name, bool add, real radius)
{
	if (object_index == NONE)
		return;
	long count = g_object_shadow_marker_count;
	long i;
	for (i = 0; i < count; i++)
	{
		if (g_object_shadow_markers.entries[i].object_index == object_index)
		{
			if (add)
			{
				s_object_shadow_marker *entry = &g_object_shadow_markers.entries[i];
				entry->marker_name = marker_name;
				entry->radius = radius;
			}
			else
			{
				count--;
				g_object_shadow_marker_count = count;
				if (i < count)
					g_object_shadow_markers.entries[i] = g_object_shadow_markers.entries[count];
			}
			return;
		}
	}
	if (add && (dword)count < 16)
	{
		s_object_shadow_marker *entry = &g_object_shadow_markers.entries[count];
		g_object_shadow_marker_count = count + 1;
		entry->object_index = object_index;
		entry->marker_name = marker_name;
		entry->radius = radius;
	}
}

real vector3f_normalize_get_length(vector3f *v);

/* Turns vector, in the plane of both, until it is perpendicular to axis, and scales it to length 1. The
   result is that of vector3f_normalize_get_length, 0 when the two are parallel. */
// @retail 0x31b40
real vector3f_make_perpendicular_to_axis(vector3f const *axis, vector3f *vector)
{
	vector3f cross;
	cross3f(vector, axis, &cross);
	normalize3d(&cross);
	cross3f_staged(axis, &cross, vector);
	return vector3f_normalize_get_length(vector);
}

#include "light_datum.h"

struct s_visibility_list_flags_view
{
    long maximum_count;
    short count;
    short unknown06;
    word *entry_flags;
    long *item_indices;
};
struct s_visibility_lists_flags_view
{
    byte unknown00[0xc];
    s_visibility_list_flags_view *clusters;
    void *lights;
    s_visibility_list_flags_view *objects;
    s_visibility_list_flags_view *instances;
};

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* Bit 12 marks lit entries and bit 13 marks shadow casters in the object, cluster and instance lists. */
static __forceinline void light_update_visibility_flags(s_visibility_lists_flags_view *state, long parent_index,
    long root_index, bool update_objects, bool update_geometry, bool casts_shadow, bool is_lit)
{
    if (update_objects)
    {
        for (long i = 0; i < state->objects->count; ++i)
            if (parent_index == NONE || parent_index == state->objects->item_indices[(short)i])
            {
                word *value = &state->objects->entry_flags[(short)i];
                short flags = *value;
                SET_FLAG(flags, 13, casts_shadow);
                SET_FLAG(flags, 12, is_lit);
                *value = flags;
            }
        if (parent_index != root_index)
        {
            for (long i = 0; i < state->objects->count; ++i)
                if (root_index == NONE || root_index == state->objects->item_indices[(short)i])
                {
                    word *value = &state->objects->entry_flags[(short)i];
                    short flags = *value;
                    SET_FLAG(flags, 13, casts_shadow);
                    SET_FLAG(flags, 12, is_lit);
                    *value = flags;
                }
        }
    }
    if (update_geometry)
    {
        for (long i = 0; i < state->clusters->count; ++i)
        {
            word *value = &state->clusters->entry_flags[(short)i];
            short flags = *value;
            SET_FLAG(flags, 13, casts_shadow);
            SET_FLAG(flags, 12, is_lit);
            *value = flags;
        }
        for (long i = 0; i < state->instances->count; ++i)
        {
            word *value = &state->instances->entry_flags[(short)i];
            short flags = *value;
            SET_FLAG(flags, 13, casts_shadow);
            SET_FLAG(flags, 12, is_lit);
            *value = flags;
        }
    }
}

// Flags 0x10000 and 0x20000 keep level geometry and objects lit but disable their shadows, respectively.
// Any bit in 0x3800 then recomputes both flags for the parent and root. With 0x2000 set, 0x800 disables
// lighting and 0x1000 disables shadow casting. Either object index set to NONE selects all objects.
// @retail 0x31660
void light_mark_shadow_casters(long light_index, long light_tag_index, s_visibility_lists_flags_view *state,
    long parent_index, long root_index, bool is_spherical, bool *casts_shadow)
{
    s_light_datum *entry = &((s_light_datum *)g_lights->data)[light_index & 0xffff];
    dword const *definition = (dword const *)g_tag_instances[light_tag_index & 0xffff].bytes;
    if (*definition & 0x10000)
        light_update_visibility_flags(state, NONE, NONE, false, true, false, true);
    if (*definition & 0x20000)
        light_update_visibility_flags(state, NONE, NONE, true, false, false, true);
    if (*definition & 0x3800)
    {
        byte flag11 = (byte)~(*definition >> 11);
        byte flag13_source = (byte)~(*definition >> 13);
        byte flag12_source = (byte)~(*definition >> 12);
        byte flag12 = (flag11 | flag13_source) & 1;
        byte flag13 = (flag12_source | flag13_source) & 1;
        light_update_visibility_flags(state, parent_index, root_index, true, false, flag13 != 0, flag12 != 0);
    }
    if (state->clusters->count > 0 && (*definition & 4) && state->clusters->count > 1)
    {
        *(real *)((byte *)entry + 0xf8) = 1.0f;
        // The inverted null test skips this store because the only caller always passes a shadow flag.
        if (!casts_shadow && !is_spherical)
        {
            for (long i = 0; i < state->clusters->count; ++i)
            {
                word *value = &state->clusters->entry_flags[(short)i];
                *value |= 0x3000;
            }
            *casts_shadow = true;
        }
    }
}


s_object_shadow_marker_storage g_object_shadow_markers;
