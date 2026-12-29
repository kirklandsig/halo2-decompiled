// @flags /O2 /GL-
// The builder scales both bodies' inverse inertia and inverse mass while it builds the contact
// constraint. It schedules callbacks on either side of the constraint so the solver applies the
// same scales and restores the original values afterward.

#include "physlib_contact_modifiers.h"

#define k_inverse_mass_term_count 4

enum
{
	k_saved_inverse_mass_term_count = 8
};

// Builds the contact constraint with the inverse mass and inverse inertia of each body multiplied by its scale.
// One solver callback before the contact applies the scales and one after it restores the original values.
// @retail 0x315740
void c_physlib_mass_scaled_contact::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	s_physlib_accumulator_prefix *accumulator_a = (s_physlib_accumulator_prefix *)((s_physlib_contact_modifier_pair const *)input)->a;
	s_physlib_accumulator_prefix *accumulator_b = (s_physlib_accumulator_prefix *)((s_physlib_contact_modifier_pair const *)input)->b;
	s_physlib_contact_operation_cursors *cursors = (s_physlib_contact_operation_cursors *)output;
	physlib_solver_begin_contact_modifier((s_physlib_contact_modifier_pair const *)input, cursors);
	float first_scale = modifier.scale_a;
	float second_scale = scale_b;
	s_physlib_mass_restore *record = (s_physlib_mass_restore *)physlib_solver_append_callback(
		(t_physlib_solver_callback)physlib_scale_masses, sizeof(s_physlib_mass_restore), input, cursors);
	record->scale_a = first_scale;
	record->scale_b = second_scale;
	record->a = accumulator_a;
	record->b = accumulator_b;
	__declspec(align(16)) float saved[k_saved_inverse_mass_term_count];
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		saved[i] = accumulator_a->inverse_inertia_and_mass[i];
	}
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		saved[i + k_inverse_mass_term_count] = accumulator_b->inverse_inertia_and_mass[i];
	}
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		accumulator_a->inverse_inertia_and_mass[i] = first_scale * accumulator_a->inverse_inertia_and_mass[i];
	}
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		accumulator_b->inverse_inertia_and_mass[i] = second_scale * accumulator_b->inverse_inertia_and_mass[i];
	}

	c_physlib_default_contact_constraint::build(input, output);

	// Save the originals for the solver's restore callback and restore both bodies' solver accumulators
	// (their per-step velocity and mass records) now.
	record = (s_physlib_mass_restore *)physlib_solver_append_callback(
		(t_physlib_solver_callback)physlib_restore_masses, sizeof(s_physlib_mass_restore), input, cursors);
	for (int i = 0; i < k_saved_inverse_mass_term_count; ++i)
	{
		record->saved[i] = saved[i];
	}
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		accumulator_a->inverse_inertia_and_mass[i] = saved[i];
	}
	for (int i = 0; i < k_inverse_mass_term_count; ++i)
	{
		accumulator_b->inverse_inertia_and_mass[i] = saved[i + k_inverse_mass_term_count];
	}
	record->b = accumulator_b;
	record->a = accumulator_a;
}
