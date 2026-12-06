// @flags /O2 /Ob1 /GL-
#include "lane_b_constraint_dependencies.h"
#include "contact_constraint_315510.h"
#include "contact_modifiers_315340.h"
#include <string.h>

// @retail 0x31bdf0
void contact_default_31c000::build(lane_a_solver_input const *input, lane_a_solver_output *output)
{
	lane_b_contact_build(points.data, points.size, properties.data, &solver_data, input, output);
}

// The modifier functions read only the primary table of each prototype.
// Startup constructs them in this order, and shutdown destroys them in reverse.
class c_contact_prototypes
{
	contact_sizes_315720 mass_scales;
	contact_sizes_3155f0 velocity;
	contact_default_31c000 unmodified;

	static void *primary_table(contact_default_31c000 const &object)
	{
		void *table;
		memcpy(&table, &object, sizeof(table));
		return table;
	}

public:
	c_contact_prototypes()
	{
		g_480770 = primary_table(mass_scales);
		g_480880 = primary_table(velocity);
		g_480990 = primary_table(unmodified);
	}
};

typedef char assert_contact_prototypes_size[sizeof(c_contact_prototypes) == 3 * 0x110 ? 1 : -1];
static c_contact_prototypes g_contact_prototypes;
