// @flags /O2 /GL- /Op
// Builds a contact constraint that accounts for a moving surface. A solver callback adds the
// signed surface velocity along each of the two friction directions to the corresponding row.
// This file only builds the rows and the callback's record. The callback itself is
// physlib_contact_apply_velocity_bias in physlib_contact_modifiers.cpp.
// The builder reads the velocity from body A's surface velocity property and ignores the modifier's
// stored velocity pointer. The contact modifier supplies the sign in scale_b.
#include "physlib_contact_modifiers.h"
#include "physlib_components.h"

enum
{
	k_velocity_bias_callback_size = 0x20 // s_physlib_contact_velocity_bias takes the first 0x14 bytes
};

// Builds the contact constraint and adds a callback to bias friction if body A supplies a surface velocity
// and the base contact builder writes friction rows. Each contact point has one row, for the force along its
// normal. The friction rows follow, so they exist if the builder writes more bytes than the point rows need.
// @retail 0x315620
void c_physlib_velocity_bias_contact::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	s_physlib_contact_operation_cursors *cursors = (s_physlib_contact_operation_cursors *)output;
	unsigned char *start = (unsigned char *)cursors->term;
	c_physlib_default_contact_constraint::build(input, output);
	c_physlib_entity_view const *body = (c_physlib_entity_view const *)body_a;
	float const *velocity = (float const *)physlib_entity_surface_velocity_pointer_get(body);
	if (velocity)
	{
		long contact_bytes = points.size * (long)sizeof(s_physlib_contact_solver_row);
		if ((unsigned char *)cursors->term - start != contact_bytes)
		{
			s_physlib_contact_velocity_bias *record = (s_physlib_contact_velocity_bias *)physlib_solver_append_callback(
				(t_physlib_solver_callback)physlib_contact_apply_velocity_bias, k_velocity_bias_callback_size, input, cursors);
			float sign = scale_b;
			for (int i = 0; i < k_physlib_contact_vector_lanes; ++i)
			{
				record->velocity[i] = sign * velocity[i];
			}
			record->terms = (s_physlib_contact_solver_row *)(start + contact_bytes);
		}
	}
}
