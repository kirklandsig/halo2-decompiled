// @flags /O2 /GL- /Op
// Body A's surface velocity property points to the velocity used to bias the friction rows.
// The contact modifier supplies the sign. The solver ignores its stored velocity pointer.
#include "havok_contact_modifiers.h"
#include "havok_components.h"

enum
{
	k_velocity_bias_callback_size = 0x20,
	k_velocity_component_count = 4
};

// Each point accounts for one solver row. The callback applies the scaled velocity to the two rows
// that follow the point data and is only needed when the solver writes extra terms.
// @retail 0x315620
void c_havok_velocity_bias_contact::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	s_havok_contact_operation_cursors *cursors = (s_havok_contact_operation_cursors *)output;
	unsigned char *start = (unsigned char *)cursors->term;
	c_havok_default_contact_constraint::build(input, output);
	hkEntity const *body = (hkEntity const *)body_a;
	float const *velocity = (float const *)havok_entity_surface_velocity_pointer_get(body);
	if (velocity)
	{
		long contact_bytes = points.size * (long)sizeof(s_havok_contact_solver_row);
		if ((unsigned char *)cursors->term - start != contact_bytes)
		{
			s_havok_contact_velocity_bias *record = (s_havok_contact_velocity_bias *)havok_solver_append_callback(
				(t_havok_solver_callback)havok_contact_apply_velocity_bias, k_velocity_bias_callback_size, input, cursors);
			float scale = scale_b;
			for (int i = 0; i < k_velocity_component_count; ++i)
			{
				record->velocity[i] = scale * velocity[i];
			}
			record->terms = (s_havok_contact_solver_row *)(start + contact_bytes);
		}
	}
}
