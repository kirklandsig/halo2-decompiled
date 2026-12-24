// Contact modifiers share storage for two inverse mass scales or a velocity and its sign.
// The solver callbacks use these records to apply the change to one contact.

#ifndef HAVOK_CONTACT_MODIFIERS_H
#define HAVOK_CONTACT_MODIFIERS_H
#include "havok_constraint_builders.h"

extern void *g_havok_unmodified_contact_table;
extern void *g_havok_mass_scaled_contact_table;
extern void *g_havok_velocity_bias_contact_table;

// The contact starts at offset 0x10 in the manager. Its owner accounts for the extra
// solver operations before the modifier replaces the contact's virtual table.
struct s_havok_contact_modifier_view
{
	void *table;
	unsigned char unknown04[8];
	hkEntity *body_a, *body_b;
	s_havok_constraint_owner *owner;
	unsigned char unknown18[0x28];
	union { float scale_a; void const *velocity; } value;
	float scale_b;
};
struct s_havok_contact_solver_row { float linear[4], angular_a[4], angular_b[4]; };
struct s_havok_contact_velocity_bias { float velocity[4]; s_havok_contact_solver_row *terms; };
void __cdecl havok_contact_apply_velocity_bias(void *, s_havok_contact_velocity_bias *);

struct s_havok_accumulator_prefix { float state[12]; float inverse_mass[4]; };
struct s_havok_mass_restore
{
	float saved[8];
	float scale_a, scale_b;
	s_havok_accumulator_prefix *a, *b;
};
void __cdecl havok_scale_masses(void *, s_havok_mass_restore *);
void __cdecl havok_restore_masses(void *, s_havok_mass_restore *);
#endif
