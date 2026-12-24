// @flags /O2 /GL-
#include "contact_modifiers_315340.h"
#include <string.h>

void *g_havok_unmodified_contact_table;
void *g_havok_mass_scaled_contact_table;
void *g_havok_velocity_bias_contact_table;

static __forceinline unsigned long modifier_scale_bits(float const &value)
{
	unsigned long bits;
	memcpy(&bits, &value, sizeof(bits));
	return bits;
}

static __forceinline void install_mass_scales(s_havok_contact_modifier_view *contact,
	unsigned long const &a, unsigned long const &b)
{
	// Retail copies integer words through the scalar parameters' home slots.
	// The compiler copies a float read from memory as a word, so nothing goes
	// through x87.
	contact->value.scale_a = *(float const *)&a;
	s_havok_constraint_sizes sizes;
	sizes.total = 0;
	sizes.term_bytes = 0;
	sizes.results = 0;
	contact->scale_b = *(float const *)&b;
	sizes.op_bytes = 0x88;
	contact->owner->add((s_havok_contact_constraint_prefix *)contact, &sizes);
	contact->table = g_havok_mass_scaled_contact_table;
}

// Installs inverse mass scales on an unmodified contact in the order of its two bodies.
// @retail 0x315340
void __cdecl havok_contact_set_mass_scales(void *manager, hkEntity *first, hkEntity *second, float scale_first, float scale_second)
{
	s_havok_contact_modifier_view *contact = (s_havok_contact_modifier_view *)((unsigned char *)manager + 0x10);
	if (contact->table == g_havok_unmodified_contact_table)
	{
		unsigned long a, b;
		if (first == contact->body_a)
		{
			a = modifier_scale_bits(scale_first);
			b = modifier_scale_bits(scale_second);
		}
		else
		{
			b = modifier_scale_bits(scale_first);
			a = modifier_scale_bits(scale_second);
		}
		install_mass_scales(contact, a, b);
	}
}

static __forceinline void store_modifier_sign(float *out, float value)
{
	// The selected sign is spilled to its parameter slot, then copied as a word.
	*(unsigned long *)out = *(unsigned long const volatile *)&value;
}

// Adds a velocity modifier to an unmodified contact with the sign chosen for the specified body.
// @retail 0x3153c0
void __cdecl havok_contact_set_velocity(void *manager, void *body, void const *velocity)
{
	s_havok_contact_modifier_view *contact = (s_havok_contact_modifier_view *)((unsigned char *)manager + 0x10);
	float sign = 1.0f;
	if (contact->body_a == body) sign = -1.0f;
	if (contact->table == g_havok_unmodified_contact_table)
	{
		contact->value.velocity = velocity;
		store_modifier_sign(&contact->scale_b, sign);
		s_havok_constraint_sizes sizes;
		sizes.total = 0;
		sizes.term_bytes = 0;
		sizes.results = 0;
		sizes.op_bytes = 0x28;
		contact->owner->add((s_havok_contact_constraint_prefix *)contact, &sizes);
		contact->table = g_havok_velocity_bias_contact_table;
	}
}

// Apply a velocity projection to the fourth component of two consecutive
// linear solver rows. The input words need not have vector alignment.
// @retail 0x315440
void __cdecl havok_contact_apply_velocity_bias(void *, s_havok_contact_velocity_bias *record)
{
	s_havok_contact_solver_row *terms = record->terms;
	__m128 velocity, first, second;
	for (int i = 0; i < 4; ++i) velocity.m128_f32[i] = record->velocity[i];
	for (int i = 0; i < 4; ++i) first.m128_f32[i] = terms[0].linear[i];
	for (int i = 0; i < 4; ++i) second.m128_f32[i] = terms[1].linear[i];
	__m128 a = _mm_mul_ps(first, velocity);
	__m128 ay = _mm_shuffle_ps(a, a, 0x55);
	__m128 az = _mm_shuffle_ps(a, a, 0xaa);
	float first_bias;
	_mm_store_ss(&first_bias, _mm_add_ss(az, _mm_add_ss(ay, a)));
	__m128 b = _mm_mul_ps(second, velocity);
	__m128 by = _mm_shuffle_ps(b, b, 0x55);
	__m128 bz = _mm_shuffle_ps(b, b, 0xaa);
	float second_bias;
	_mm_store_ss(&second_bias, _mm_add_ss(bz, _mm_add_ss(by, b)));
	terms[0].linear[3] += first_bias;
	terms[1].linear[3] += second_bias;
}
