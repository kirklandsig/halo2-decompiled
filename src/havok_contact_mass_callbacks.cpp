// @flags /O2 /GL-
// For one contact, the solver scales each body's three inverse inertia terms and inverse mass,
// then restores them. These four values start at offset 0x30 in each accumulator.

#include <xmmintrin.h>

enum
{
	k_accumulator_prefix_float_count = 12,
	k_inverse_mass_term_count = 4,
	k_saved_inverse_mass_term_count = 8
};

struct s_havok_accumulator_prefix
{
	float state[k_accumulator_prefix_float_count];
	float inverse_mass[k_inverse_mass_term_count];
};

struct s_havok_mass_restore
{
	float saved[k_saved_inverse_mass_term_count];
	float scale_a;
	float scale_b;
	s_havok_accumulator_prefix *a;
	s_havok_accumulator_prefix *b;
};

// Multiplies both bodies' inverse inertia and inverse mass by the contact's scale factors.
// The volatile references preserve the order of the factor loads to match the original's code.
// @retail 0x315280
void __cdecl havok_scale_masses(void *, s_havok_mass_restore *record)
{
	{
		float const volatile &factor = record->scale_a;
		record->a->inverse_mass[0] = factor * record->a->inverse_mass[0];
	}
	{
		float const volatile &factor = record->scale_a;
		record->a->inverse_mass[1] = factor * record->a->inverse_mass[1];
	}
	record->a->inverse_mass[2] *= record->scale_a;
	{
		float const volatile &factor = record->scale_a;
		record->a->inverse_mass[3] = factor * record->a->inverse_mass[3];
	}
	record->b->inverse_mass[0] *= record->scale_b;
	{
		float const volatile &factor = record->scale_b;
		record->b->inverse_mass[1] = factor * record->b->inverse_mass[1];
	}
	record->b->inverse_mass[2] *= record->scale_b;
	record->b->inverse_mass[3] *= record->scale_b;
}

// Restores both bodies' saved inverse inertia and inverse mass after solving the contact.
// @retail 0x3152f0
void __cdecl havok_restore_masses(void *, s_havok_mass_restore *record)
{
	record->a->inverse_mass[0] = record->saved[0];
	record->a->inverse_mass[1] = record->saved[1];
	record->a->inverse_mass[2] = record->saved[2];
	record->a->inverse_mass[3] = record->saved[3];
	record->b->inverse_mass[0] = record->saved[4];
	record->b->inverse_mass[1] = record->saved[5];
	record->b->inverse_mass[2] = record->saved[6];
	record->b->inverse_mass[3] = record->saved[7];
}
