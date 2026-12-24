// @flags /O2 /Ob1 /GL-
#include "lane_b_constraint_dependencies.h"
#include "contact_constraint_315510.h"
#include "contact_modifiers_315340.h"
#include <string.h>

// @retail 0x31bdf0
void c_havok_default_contact_constraint::build(s_havok_solver_input const *input, s_havok_solver_output *output)
{
	havok_contact_build(points.data, points.size, properties.data, &solver_data, input, output);
}

// The modifier functions read only the primary table of each prototype.
// Startup constructs them in this order, and shutdown destroys them in reverse.
class c_contact_prototypes
{
	c_havok_mass_scaled_contact mass_scales;
	c_havok_velocity_bias_contact velocity;
	c_havok_default_contact_constraint unmodified;

	static void *primary_table(c_havok_default_contact_constraint const &object)
	{
		void *table;
		memcpy(&table, &object, sizeof(table));
		return table;
	}

public:
	c_contact_prototypes()
	{
		g_havok_mass_scaled_contact_table = primary_table(mass_scales);
		g_havok_velocity_bias_contact_table = primary_table(velocity);
		g_havok_unmodified_contact_table = primary_table(unmodified);
	}
};

typedef char assert_contact_prototypes_size[sizeof(c_contact_prototypes) == 3 * 0x110 ? 1 : -1];
static c_contact_prototypes g_contact_prototypes;
