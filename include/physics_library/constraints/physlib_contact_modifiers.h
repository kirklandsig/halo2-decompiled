/* A contact can change the masses the solver sees or add a surface velocity to friction.
   physlib_contact_set_mass_scales and physlib_contact_set_velocity in physlib_contact_modifiers.cpp install a modifier.
   The first modifier installed on a contact stays in effect. */

#ifndef PHYSLIB_CONTACT_MODIFIERS_H
#define PHYSLIB_CONTACT_MODIFIERS_H

#include "physlib_constraint_builders.h"

/* The fields of a contact constraint that installing a modifier reads or changes. The contact starts at
   offset 0x10 in c_physlib_contact_constraint_manager. Its owner reserves space for extra solver operations before the modifier
   replaces the contact's virtual table. */
struct s_physlib_contact_modifier_view
{
	void *table;
	unsigned char unknown04[8];
	c_physlib_entity_view *body_a;
	c_physlib_entity_view *body_b;
	s_physlib_constraint_owner *owner;
	unsigned char unknown18[0x28];
	union
	{
		float scale_a;
		void const *velocity; // Saved by the modifier. The builder reads body A's surface velocity instead.
	} value;
	float scale_b; // For velocity this holds the sign, -1 for body A or +1 for B
};

/* A solver row describes force or torque in one direction. Each contact normal and each of the two
   sliding friction directions uses a row with a linear direction and two angular terms.
   The separate row for turning friction has only angular terms. */
struct s_physlib_contact_solver_row
{
	float linear[k_physlib_contact_vector_lanes]; // Fourth lane includes the velocity bias
	float angular_a[k_physlib_contact_vector_lanes];
	float angular_b[k_physlib_contact_vector_lanes];
};

/* The contact builder saves the signed surface velocity and the first of two friction rows. */
struct s_physlib_contact_velocity_bias
{
	float velocity[k_physlib_contact_vector_lanes];
	s_physlib_contact_solver_row *terms;
};

/* A solver accumulator holds a body's velocity and mass data for the current step.
   The mass callbacks need only the beginning of the record, s_physlib_solver_velocity_accumulator in
   physlib_solver_dispatch.h. */
struct s_physlib_accumulator_prefix
{
	enum { k_accumulator_prefix_float_count = 12 };

	float state[k_accumulator_prefix_float_count];
	float inverse_inertia_and_mass[k_physlib_contact_vector_lanes]; // Three inverse inertia terms, then inverse mass
};

/* The builder writes two records. The callback before the contact reads the scales. The callback
   after it reads saved, with A's four original terms followed by B's. Both callbacks use pointers
   to the two bodies' solver accumulators. */
struct s_physlib_mass_restore
{
	float saved[2 * k_physlib_contact_vector_lanes];
	float scale_a;
	float scale_b;
	s_physlib_accumulator_prefix *a;
	s_physlib_accumulator_prefix *b;
};

/* The virtual tables of the plain contact and its two modified forms. The one a contact currently holds
   identifies which modifier, if any, it already has. physlib_contact_constraint_build.cpp sets these at startup. */
extern void *g_physlib_unmodified_contact_table;
extern void *g_physlib_mass_scaled_contact_table;
extern void *g_physlib_velocity_bias_contact_table;

/* Adds the projection of the surface velocity along each friction direction to its row. */
void __cdecl physlib_contact_apply_velocity_bias(void *, s_physlib_contact_velocity_bias *record);

/* physlib_scale_masses multiplies each body's inverse mass and three inverse inertia terms
   by its scale for this contact. physlib_restore_masses restores the saved terms before
   the next contact. */
void __cdecl physlib_scale_masses(void *, s_physlib_mass_restore *record);
void __cdecl physlib_restore_masses(void *, s_physlib_mass_restore *record);

#endif
