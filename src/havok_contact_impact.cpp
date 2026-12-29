// @flags /O2 /Gr /arch:SSE
// Deciding whether a contact is hard enough to count as an impact on a moving body, by its speed. The contact
// speed limiter asks this and slows the body down when the answer is yes.
#include "havok_matrix_compare.h"
#include "havok_motion_kinds.h"
#include "object_kinds.h"
#include "havok_components.h"
#include "havok_contact_impact.h"
#include "havok_collision_listeners.h"
#include "unit_record.h"

struct s_havok_contact_alignment_test;

/* Writes the value of an entity's property, or 0 if it has no such property. */
static __forceinline void havok_entity_property_out(hkEntity const *entity, dword key, long *out)
{
	for (long i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].key == key)
		{
			*out = entity->m_properties[i].value.m_data;
			return;
		}
	}
	*out = 0;
}

/* Looks up the moving entity's body index and the opposing entity's component index.
   Nothing reads the body index. Written this way to match the original's code. */
struct s_contact_entity_lookup
{
	long *moving_body_index;
	long opposing_component_index;

	__forceinline s_contact_entity_lookup(hkEntity const *moving, hkEntity const *opposing, long *body_out)
		: moving_body_index(body_out)
	{
		havok_entity_property_out(moving, HAVOK_PROPERTY_RIGID_BODY_INDEX, moving_body_index);
		opposing_component_index = havok_entity_property_get(opposing, HAVOK_PROPERTY_COMPONENT_INDEX);
	}
};

/* Computes the length of a vector. Both this helper and the distance helper ignore the
   fourth component. The vector math stays in these helpers to match the original's code. */
static __forceinline void havok_vector_length3(hkVector4 const &vector, real *length)
{
	__m128 squared = _mm_mul_ps(vector.m_quad, vector.m_quad);
	__m128 accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, k_havok_splat_y), squared);
	accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, k_havok_splat_z), accumulated);
	accumulated = _mm_sqrt_ss(accumulated);
	_mm_store_ss(length, accumulated);
}

/* Writes the distance between two vectors to length. Uses only the first three components. */
static __forceinline void havok_vector_distance3(hkVector4 const &first, hkVector4 const &second, real *length)
{
	__m128 difference = _mm_sub_ps(first.m_quad, second.m_quad);
	difference = _mm_mul_ps(difference, difference);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, k_havok_splat_y), difference);
	sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, k_havok_splat_z), sum);
	sum = _mm_sqrt_ss(sum);
	_mm_store_ss(length, sum);
}

/* Records the impact speed on the moving component and returns true if the speed exceeds limit
   and the biped checks allow the hit. Otherwise returns false.
   Against a fixed body only absolute speed counts. Otherwise the lower of absolute
   and relative speed counts. The recorder receives the excess over target_speed,
   the speed to which the caller then slows the body.
   During its lunge countdown a biped ignores hits if the opposing component index
   differs from NONE. Outside ragdoll mode a biped also needs closing_speed above
   limit for a face-on hit. A pair without a surface counts as face-on. */
// @retail 0x279410
bool __cdecl havok_contact_try_record_impact(s_component_contact_pair const *pair, hkEntity *moving,
	hkEntity *opposing, real limit, real target_speed, real closing_speed)
{
	long component_index = havok_entity_property_get(moving, HAVOK_PROPERTY_COMPONENT_INDEX);
	long other_component_index;
	{
		long body_index;
		s_contact_entity_lookup lookup(moving, opposing, &body_index);
		other_component_index = lookup.opposing_component_index;
	}
	s_havok_component *moving_component = havok_component_get(component_index);
	// The component links the physics entity to its game object, whose type selects the biped checks.
	s_object_common_datum *moving_object = (s_object_common_datum *)havok_object_get(moving_component->object_index);
	// The original looks up the moving component again if the opposing index differs from NONE.
	// A missing property gives zero, which also passes. The biped test checks the same object twice.
	s_havok_component *moving_component_again = other_component_index != NONE ? havok_component_get(component_index) : NULL;
	s_object_common_datum *moving_object_again = moving_component_again ?
		(s_object_common_datum *)havok_object_get(moving_component_again->object_index) : NULL;

	// The event supplies entities. The rigid body view exposes their motions.
	real absolute_speed;
	havok_vector_length3(((hkRigidBody *)moving)->m_motion->m_linear_velocity, &absolute_speed);
	real speed = absolute_speed;
	if (((hkRigidBody *)opposing)->m_motion->kind_code() != _havok_motion_kind_fixed)
	{
		real relative_speed;
		havok_vector_distance3(((hkRigidBody *)moving)->m_motion->m_linear_velocity,
			((hkRigidBody *)opposing)->m_motion->m_linear_velocity, &relative_speed);
		if (absolute_speed > relative_speed)
		{
			speed = relative_speed;
		}
	}

	s_biped_record *moving_biped = NULL;
	// A lunge resets the countdown to 0.3 seconds in ticks.
	// While it runs, the biped skips impacts if the opposing component index differs from NONE.
	if (moving_object->object_type == _object_kind_biped)
	{
		moving_biped = (s_biped_record *)havok_object_get(moving_component->object_index);
		if (moving_biped->lunge_countdown && moving_object_again && moving_object_again->object_type == _object_kind_biped)
		{
			return false;
		}
	}
	bool result;
	// A biped outside ragdoll mode also needs closing speed above the limit for a face-on hit.
	// A glancing hit needs only speed above the limit. A pair without a surface counts as face-on.
	if (moving_biped && !moving_biped->ragdoll_mode)
	{
		real clamped_closing_speed = closing_speed;
		if (clamped_closing_speed > speed)
		{
			clamped_closing_speed = speed;
		}
		result = clamped_closing_speed > limit;
		if (!result && speed > limit && !havok_contact_is_face_on((s_havok_contact_alignment_test *)pair))
		{
			result = true;
		}
	}
	else if (speed > limit)
	{
		result = true;
	}
	else
	{
		return false;
	}
	if (result)
	{
		havok_component_record_impact_speed(pair, moving_component, speed - target_speed);
	}
	return result;
}
