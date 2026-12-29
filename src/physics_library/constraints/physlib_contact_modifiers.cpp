// @flags /O2 /GL-
// Installs inverse mass scaling or a velocity bias on a contact, and applies a velocity bias
// during solving. A contact can take only one modifier. The first change selects it and
// reserves space for the extra solver operations.

#include "physlib_contact_modifiers.h"
#include "physlib_constraint_manager.h"
#include <string.h>

enum
{
	k_velocity_bias_operation_bytes = 0x28,
	k_mass_scale_operation_bytes = 0x88,
	k_vector4_component_count = 4,
	k_shuffle_broadcast_y = 0x55,
	k_shuffle_broadcast_z = 0xaa
};

// The virtual tables of the plain contact and its two modified forms. Storing one in a contact changes
// which functions the solver calls for it. physlib_contact_constraint_build.cpp sets all three at startup.
void *g_physlib_unmodified_contact_table;
void *g_physlib_mass_scaled_contact_table;
void *g_physlib_velocity_bias_contact_table;

static __forceinline unsigned long modifier_scale_bits(float const &value)
{
	unsigned long bits;
	memcpy(&bits, &value, sizeof(bits));
	return bits;
}

static __forceinline void install_mass_scales(s_physlib_contact_modifier_view *contact,
	unsigned long const &scale_a_bits, unsigned long const &scale_b_bits)
{
	// The scales pass through integer words to match the original's code.
	contact->value.scale_a = *(float const *)&scale_a_bits;
	s_physlib_constraint_info sizes;
	sizes.maximum_term_bytes = 0;
	sizes.term_bytes = 0;
	sizes.result_count = 0;
	contact->scale_b = *(float const *)&scale_b_bits;
	sizes.operation_bytes = k_mass_scale_operation_bytes;
	contact->owner->add((s_physlib_contact_constraint_prefix *)contact, &sizes);
	contact->table = g_physlib_mass_scaled_contact_table;
}

// Installs inverse mass and inverse inertia scales on a contact that has no modifier yet.
// Orders the scales by the bodies in the contact, which can differ from the caller's order.
// @retail 0x315340
void __cdecl physlib_contact_set_mass_scales(void *manager, c_physlib_entity_view *first, c_physlib_entity_view *second, float scale_first, float scale_second)
{
	s_physlib_contact_modifier_view *contact = (s_physlib_contact_modifier_view *)&((c_physlib_contact_constraint_manager *)manager)->constraint;
	if (contact->table == g_physlib_unmodified_contact_table)
	{
		unsigned long scale_a_bits;
		unsigned long scale_b_bits;
		if (first == contact->body_a)
		{
			scale_a_bits = modifier_scale_bits(scale_first);
			scale_b_bits = modifier_scale_bits(scale_second);
		}
		else
		{
			scale_b_bits = modifier_scale_bits(scale_first);
			scale_a_bits = modifier_scale_bits(scale_second);
		}
		install_mass_scales(contact, scale_a_bits, scale_b_bits);
	}
}

static __forceinline void store_modifier_sign(float *out, float value)
{
	// The sign is copied as a word to match the original's code.
	*(unsigned long *)out = *(unsigned long const volatile *)&value;
}

// Installs a surface velocity bias on a contact that has no modifier yet. The sign is negative for body A
// and positive for body B. The modifier stores the sign in scale_b. The builder reads body A's surface
// velocity property and ignores the saved pointer.
// @retail 0x3153c0
void __cdecl physlib_contact_set_velocity(void *manager, void *body, void const *velocity)
{
	s_physlib_contact_modifier_view *contact = (s_physlib_contact_modifier_view *)&((c_physlib_contact_constraint_manager *)manager)->constraint;
	float sign = 1.0f;
	if (contact->body_a == body)
	{
		sign = -1.0f;
	}
	if (contact->table == g_physlib_unmodified_contact_table)
	{
		contact->value.velocity = velocity;
		store_modifier_sign(&contact->scale_b, sign);
		s_physlib_constraint_info sizes;
		sizes.maximum_term_bytes = 0;
		sizes.term_bytes = 0;
		sizes.result_count = 0;
		sizes.operation_bytes = k_velocity_bias_operation_bytes;
		contact->owner->add((s_physlib_contact_constraint_prefix *)contact, &sizes);
		contact->table = g_physlib_velocity_bias_contact_table;
	}
}

// Applies the velocity bias to the two linear friction rows following the contact point rows.
// Adds the projection along each friction direction to the fourth component of its row.
// The inputs need no vector alignment.
// @retail 0x315440
void __cdecl physlib_contact_apply_velocity_bias(void *, s_physlib_contact_velocity_bias *record)
{
	s_physlib_contact_solver_row *terms = record->terms;
	__m128 velocity;
	__m128 first_row_linear;
	__m128 second_row_linear;
	for (int i = 0; i < k_vector4_component_count; ++i)
	{
		velocity.m128_f32[i] = record->velocity[i];
	}
	for (int i = 0; i < k_vector4_component_count; ++i)
	{
		first_row_linear.m128_f32[i] = terms[0].linear[i];
	}
	for (int i = 0; i < k_vector4_component_count; ++i)
	{
		second_row_linear.m128_f32[i] = terms[1].linear[i];
	}
	__m128 first_product = _mm_mul_ps(first_row_linear, velocity);
	__m128 first_product_y = _mm_shuffle_ps(first_product, first_product, k_shuffle_broadcast_y);
	__m128 first_product_z = _mm_shuffle_ps(first_product, first_product, k_shuffle_broadcast_z);
	float first_bias;
	_mm_store_ss(&first_bias, _mm_add_ss(first_product_z, _mm_add_ss(first_product_y, first_product)));
	__m128 second_product = _mm_mul_ps(second_row_linear, velocity);
	__m128 second_product_y = _mm_shuffle_ps(second_product, second_product, k_shuffle_broadcast_y);
	__m128 second_product_z = _mm_shuffle_ps(second_product, second_product, k_shuffle_broadcast_z);
	float second_bias;
	_mm_store_ss(&second_bias, _mm_add_ss(second_product_z, _mm_add_ss(second_product_y, second_product)));
	terms[0].linear[3] += first_bias;
	terms[1].linear[3] += second_bias;
}
