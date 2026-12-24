// @flags /O2 /GL-
// The builder scales both bodies' inverse inertia and inverse mass while it builds the contact
// constraint. It schedules callbacks on either side of the constraint so the solver applies the
// same scales and restores the original values afterward.

#include "havok_contact_modifiers.h"

// @retail 0x315740
void c_havok_mass_scaled_contact::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	s_havok_accumulator_prefix *a = *(s_havok_accumulator_prefix * const *)input;
	s_havok_accumulator_prefix *b = ((s_havok_accumulator_prefix * const *)input)[1];
	s_havok_contact_operation_cursors *cursors = (s_havok_contact_operation_cursors *)output;
	havok_solver_begin_contact_modifier((s_havok_contact_modifier_pair const *)input, cursors);
	float first_scale = modifier.scale_a, second_scale = scale_b;
	s_havok_mass_restore *record = (s_havok_mass_restore *)havok_solver_append_callback(
		(t_havok_solver_callback)havok_scale_masses, 0x30, input, cursors);
	record->scale_a = first_scale;
	record->scale_b = second_scale;
	record->a = a;
	record->b = b;
	__declspec(align(16)) float saved[8];
	for (int i = 0; i < 4; ++i) saved[i] = a->inverse_mass[i];
	for (int i = 0; i < 4; ++i) saved[i + 4] = b->inverse_mass[i];
	for (int i = 0; i < 4; ++i) a->inverse_mass[i] = first_scale * a->inverse_mass[i];
	for (int i = 0; i < 4; ++i) b->inverse_mass[i] = second_scale * b->inverse_mass[i];
	c_havok_default_contact_constraint::build(input, output);
	record = (s_havok_mass_restore *)havok_solver_append_callback((t_havok_solver_callback)havok_restore_masses, 0x30, input, cursors);
	for (int i = 0; i < 8; ++i) record->saved[i] = saved[i];
	for (int i = 0; i < 4; ++i) a->inverse_mass[i] = saved[i];
	for (int i = 0; i < 4; ++i) b->inverse_mass[i] = saved[i + 4];
	record->b = b;
	record->a = a;
}
