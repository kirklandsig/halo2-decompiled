// @flags /O2 /arch:SSE /Gr
/* HAVOK_CONTACT_MASS_SCALING.CPP: whether the ratio of two lengths lies outside the
   allowed range */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <xmmintrin.h>

/* the smallest allowed ratio (set at run time) */
extern real const g_45df78;

// retail sets this at start-up (0x377750) from the constant at 0x45df78
real g_havok_minimum_mass_ratio = g_45df78;

// Checks whether two masses of at least 0.001 have a ratio outside the allowed range.
// @retail 0x181e90
bool havok_mass_ratio_is_extreme(real numerator, real denominator)
{
	if (!(numerator < 0.001f) && !(denominator < 0.001f))
	{
		real ratio = numerator / denominator;
		real pinned = ratio < g_havok_minimum_mass_ratio ? g_havok_minimum_mass_ratio : (ratio > 16.0f ? 16.0f : ratio);
		if (pinned != ratio)
		{
			return true;
		}
	}
	return false;
}

struct s_scale_definition;
struct s_scale_owner
{
	byte unknown00[0x3c];
	s_scale_definition *definition;
	real get_inverse_scale() const;
};

struct s_havok_motion_mass_view
{
	byte field_0[0x2c];
	real inverse_mass;
};

PRIVATE __forceinline real havok_body_get_mass(s_scale_owner const *arg_0)
{
	real local_0 = ((s_havok_motion_mass_view const *)arg_0->definition)->inverse_mass;
	real local_1;
	if (local_0 == 0.0f)
		local_1 = 0.0f;
	else
		local_1 = 1.0f / local_0;
	return local_1;
}

// Computes contact scales for two bodies, reducing only the first when their mass ratio exceeds limits.
// @retail 0x181ee0
void __cdecl havok_contact_compute_mass_scales(s_scale_owner const *a, s_scale_owner const *b, real *scale_a, real *scale_b)
{
	real inverse_a = havok_body_get_mass(a);
	real inverse_b = havok_body_get_mass(b);

	*scale_a = 1.0f;
	*scale_b = 1.0f;
	if (!(inverse_a < 0.001f) && !(inverse_b < 0.001f))
	{
		real ratio = inverse_a / inverse_b;
		if (ratio > 0.001f)
		{
			if (ratio < g_havok_minimum_mass_ratio)
			{
				*scale_a = ratio / g_havok_minimum_mass_ratio;
				*scale_b = 1.0f;
			}
			else if (ratio > 16.0f)
			{
				*scale_a = 16.0f / ratio;
				*scale_b = 1.0f;
			}
		}
	}
}
/* a Havok transform: three rotation columns and a translation */
struct s_havok_transform
{
	__m128 rotation[3];
	__m128 translation;
};

static __forceinline void havok_vector4_set(__m128 *vector, real x, real y, real z, real w)
{
	*(real volatile *)&vector->m128_f32[0] = x;
	*(real volatile *)&vector->m128_f32[1] = y;
	*(real volatile *)&vector->m128_f32[2] = z;
	*(real volatile *)&vector->m128_f32[3] = w;
}

// Copies the basis and position of a game matrix to a Havok transform without applying scale.
// @retail 0x181f80
void havok_transform_from_matrix(s_havok_transform *transform, transform4x3f const *matrix)
{
	havok_vector4_set(&transform->rotation[0], matrix->forward.i, matrix->forward.j, matrix->forward.k, 0.0f);
	havok_vector4_set(&transform->rotation[1], matrix->left.i, matrix->left.j, matrix->left.k, 0.0f);
	havok_vector4_set(&transform->rotation[2], matrix->up.i, matrix->up.j, matrix->up.k, 0.0f);
	transform->translation = _mm_set_ps(0.0f, matrix->position.z, matrix->position.y, matrix->position.x);
}
struct s_motion_entry
{
	byte field_0[0xa];
	short basis_index;
	byte field_c[4];
	long tag_index;
};

struct s_motion_basis
{
	vector3f first;
	vector3f second;
};

struct s_motion_globals_view
{
	byte field_0[0x10];
	s_motion_entry *entries;
	byte field_14[0xb4 - 0x14];
	long basis_count;
	s_motion_basis *bases;
};

bool shader_get_scroll_speeds(long tag, long index, real *first, real *second);

// Converts shader scroll speeds into a surface velocity using the material basis vectors.
// @retail 0x181db0
bool structure_get_surface_velocity(long index, vector3f *result)
{
	s_motion_entry *entry = &((s_motion_globals_view *)g_loaded_level_section)->entries[index];
	s_motion_globals_view *globals = (s_motion_globals_view *)g_loaded_level_section;
	bool valid = false;
	if (entry->basis_index != NONE && globals->basis_count > entry->basis_index)
	{
		s_motion_basis *basis = &globals->bases[entry->basis_index];
		real first, second;
		valid = shader_get_scroll_speeds(entry->tag_index, 0, &first, &second);
		if (!valid)
			valid = shader_get_scroll_speeds(entry->tag_index, 1, &first, &second);
		if (valid)
		{
			first = 0.0f - first;
			vector3f a, b;
			a.i = basis->first.i * first;
			a.j = basis->first.j * first;
			a.k = basis->first.k * first;
			second = 0.0f - second;
			b.i = basis->second.i * second;
			b.j = basis->second.j * second;
			b.k = basis->second.k * second;
			result->i = b.i + a.i;
			result->j = b.j + a.j;
			result->k = b.k + a.k;
		}
	}
	return valid;
}
