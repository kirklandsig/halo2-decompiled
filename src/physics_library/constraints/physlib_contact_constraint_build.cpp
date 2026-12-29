// @flags /O2 /Ob1 /GL-
// The physics library builds solver rows for two bodies in contact. Each row describes the force or
// torque along one axis. Startup creates one contact of each kind for its virtual table.
// The contact modifiers use these tables to recognize an ordinary contact and switch it
// to scaled masses or an added velocity.
#include "physlib_contact_row_builder.h"
#include "physlib_contact_constraints.h"
#include "physlib_contact_modifiers.h"
#include <string.h>
#include "layout_checks.h"

// Builds the solver rows for the two bodies in contact. Each point supplies one row along
// its normal. A positive friction limit adds two shared friction rows.
// With multiple points the solver can also resist turning about the contact normal.
// @retail 0x31bdf0
void c_physlib_default_contact_constraint::build(s_physlib_solver_input const *input, s_physlib_solver_output *output)
{
	physlib_contact_build(points.data, points.size, properties.data, &solver_data, input, output);
}

// Holds one contact of each kind for its virtual table. The functions that modify a contact
// (physlib_contact_set_mass_scales, physlib_contact_set_velocity) write one of these table pointers into it.
// They use only the primary virtual table of each prototype. Startup constructs the prototypes in this order,
// and shutdown destroys them in reverse.
class c_contact_prototypes
{
	c_physlib_mass_scaled_contact mass_scales;
	c_physlib_velocity_bias_contact velocity;
	c_physlib_default_contact_constraint unmodified;

	// Returns the first virtual table pointer, which selects the contact response.
	static void *primary_table(c_physlib_default_contact_constraint const &object)
	{
		void *table;
		memcpy(&table, &object, sizeof(table));
		return table;
	}

public:
	c_contact_prototypes()
	{
		g_physlib_mass_scaled_contact_table = primary_table(mass_scales);
		g_physlib_velocity_bias_contact_table = primary_table(velocity);
		g_physlib_unmodified_contact_table = primary_table(unmodified);
	}
};

CHECK_SIZE(c_contact_prototypes, 3 * (long)sizeof(c_physlib_default_contact_constraint));
static c_contact_prototypes g_contact_prototypes;
