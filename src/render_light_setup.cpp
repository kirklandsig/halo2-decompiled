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

#include "flags_storage.h"
#include "projection_storage.h"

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

// Widens a cylinder about an axis through origin until it holds the bounding spheres of the object, its
// children and its siblings. radial is its radius and axial its half length.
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

/* The bounds in pixels of a sphere (center p) seen through the camera, from its tangents in the horizontal
   and the vertical plane. A side whose tangent runs behind the eye is unbounded, and a sphere behind the eye
   gives empty bounds, with the low sides above the high ones. y is not turned over as in
   render_project_point_to_screen. */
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

/* Projects the displacement d at the point a onto the screen: the difference between the projections of the
   point and of the point moved along it, or moved the other way when that one falls on the eye plane. scale
   is used only with negate, which also turns the result round. False when the result has no length or cannot
   be found. */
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

// Chooses the shader variant that draws a shadow caster: 0 or 1 for a model (b), 2 for level geometry.
// First-person geometry (a) casts no shadow and gives -1.
// @retail 0x30cd0
long light_shadow_caster_pass_variant(bool a, bool b)
{
	if (a)
		return -1;
	if (b)
	{
				if (BIT(4) && !BIT(5))
			return 0;
		return 1;
	}
	return 2;
}

// Chooses the shader variant of the pass before a light's color, by its shadow and second color; -1 for none.
// a tells whether the material's word at +0x3e is set and c first-person geometry; b is always true. The
// switch is written this way to match the original's code.
// @retail 0x30d10
long light_shadow_receiver_pass_variant(bool a, bool b, bool c)
{
	if (BIT(0)) return NONE;
	if (*g_reset_storage.shader & 0x20) return 2;
	if (!BIT(2) || !b)
	{
		if (BIT(1) && a) return 2;
		return NONE;
	}
	if (c) return 2;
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

// Chooses the shader variant that adds the light's color, by its shape, shadow and second color. a and b are
// as in light_shadow_receiver_pass_variant.
// @retail 0x30da0
long light_color_pass_variant(bool a, bool b)
{
	if (BIT(0))
		return 1;
	if (*g_reset_storage.shader & 0x20)
		return 4;
	if (BIT(1) && a)
		return 0;
	if (BIT(2) && b)
		return 2;
	return 3;
}

// Chooses the shader variant of the extra pass for a point light with a second color, or -1.
// @retail 0x30e00
long light_second_color_pass_variant(bool a)
{
		if (BIT(0) && BIT(1) && a)
		return 0;
	return -1;
}

// Adds, changes or removes a marker of an object around which a finer shadow is drawn. key is the object,
// value the name of the marker and x the radius to cover around it. An object has one marker, and there is
// room for 16.
// @retail 0x30e30
void object_shadow_marker_set(long key, long value, bool add, real x)
{
	if (key == NONE)
		return;
	long count = g_object_shadow_marker_count;
	long i;
	for (i = 0; i < count; i++)
	{
		if (g_flags_storage.entries[i].key == key)
		{
			if (add)
			{
				s_flag_entry *entry = &g_flags_storage.entries[i];
				entry->value = value;
				entry->x = x;
			}
			else
			{
				count--;
				g_object_shadow_marker_count = count;
				if (i < count)
					g_flags_storage.entries[i] = g_flags_storage.entries[count];
			}
			return;
		}
	}
	if (add && (dword)count < 16)
	{
		s_flag_entry *entry = &g_flags_storage.entries[count];
		g_object_shadow_marker_count = count + 1;
		entry->key = key;
		entry->value = value;
		entry->x = x;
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

extern s_record_pool *g_lights;

struct s_render_entry_110
{
    long unknown00;
    long tag;
    byte unknown08[0x4c - 8];
    long object;
    long unknown50;
    short index;
    byte unknown56[0x110 - 0x56];
};

struct s_visibility_list_flags_view
{
    long identifier;
    short count;
    short unknown06;
    word *values;
    long *groups;
};
struct s_visibility_lists_flags_view
{
    byte unknown00[0xc];
    s_visibility_list_flags_view *first;
    void *unknown10;
    s_visibility_list_flags_view *second;
    s_visibility_list_flags_view *third;
};

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* Sets or clears two flags of what a light reaches: 12, it is lit, and 13, it casts a shadow. The second list
   holds the objects, of which only first_group and second_group are changed, or all for NONE. The first list
   holds the clusters and the third the instanced geometry, and these are changed as a whole. */
static __forceinline void light_update_visibility_flags(s_visibility_lists_flags_view *state, long first_group,
    long second_group, bool update_second, bool update_first_and_third, bool set13, bool set12)
{
    if (update_second)
    {
        for (long i = 0; i < state->second->count; ++i)
            if (first_group == NONE || first_group == state->second->groups[(short)i])
            {
                word *value = &state->second->values[(short)i];
                short flags = *value;
                SET_FLAG(flags, 13, set13);
                SET_FLAG(flags, 12, set12);
                *value = flags;
            }
        if (first_group != second_group)
        {
            for (long i = 0; i < state->second->count; ++i)
                if (second_group == NONE || second_group == state->second->groups[(short)i])
                {
                    word *value = &state->second->values[(short)i];
                    short flags = *value;
                    SET_FLAG(flags, 13, set13);
                    SET_FLAG(flags, 12, set12);
                    *value = flags;
                }
        }
    }
    if (update_first_and_third)
    {
        for (long i = 0; i < state->first->count; ++i)
        {
            word *value = &state->first->values[(short)i];
            short flags = *value;
            SET_FLAG(flags, 13, set13);
            SET_FLAG(flags, 12, set12);
            *value = flags;
        }
        for (long i = 0; i < state->third->count; ++i)
        {
            word *value = &state->third->values[(short)i];
            short flags = *value;
            SET_FLAG(flags, 13, set13);
            SET_FLAG(flags, 12, set12);
            *value = flags;
        }
    }
}

// Marks what the light shines on and what casts a shadow in it, by the flags of its definition: 0x10000 takes
// the shadows from the level, 0x20000 from the objects. For the two given objects, the light's parent and
// root, 0x800 takes the light away and 0x1000 the shadow, both only together with 0x2000.
// @retail 0x31660
void light_mark_shadow_casters(long index, long tag, s_visibility_lists_flags_view *state,
    long first_group, long second_group, bool skip, bool *output)
{
    s_render_entry_110 *entry = &((s_render_entry_110 *)g_lights->data)[index & 0xffff];
    dword const *definition = (dword const *)g_tag_instances[tag & 0xffff].bytes;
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
        light_update_visibility_flags(state, first_group, second_group, true, false, flag13 != 0, flag12 != 0);
    }
    if (state->first->count > 0 && (*definition & 4) && state->first->count > 1)
    {
        *(real *)((byte *)entry + 0xf8) = 1.0f;
        // The test of output is the wrong way round: the store would need a null pointer. The only caller
        // always passes one that is not null, so nothing is marked here.
        if (!output && !skip)
        {
            for (long i = 0; i < state->first->count; ++i)
            {
                word *value = &state->first->values[(short)i];
                *value |= 0x3000;
            }
            *output = true;
        }
    }
}


s_flags_storage g_flags_storage;
