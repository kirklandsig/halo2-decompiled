/* Saved world matrices and velocities of the rigid bodies in an object's physics component. Damage saves them
   before it breaks off pieces or rebuilds the component. It then applies them to the pieces and the rebuilt bodies. */

#ifndef PHYSLIB_BODY_STATES_H
#define PHYSLIB_BODY_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_physlib_component;

#define k_maximum_saved_bodies 64

/* One entry for each saved rigid body of the component. Such a body can combine several model bodies, the rigid
   bodies listed in the physics model. The index of its first model body selects its entry in the three arrays and
   its bit in valid. A set bit marks an entry that was saved. */
struct s_physlib_body_states
{
	dword valid[k_maximum_saved_bodies / 32]; /* 32 bits to a dword */
	transform4x3f matrices[k_maximum_saved_bodies];
	vector3f linear_velocities[k_maximum_saved_bodies];
	vector3f angular_velocities[k_maximum_saved_bodies];
};

CHECK_SIZE(s_physlib_body_states, 0x1308);

/* Clears valid and saves the matrix and velocities of the component's rigid bodies. A fixed body has no velocities
   and saves zero. Skips a body without model bodies and one whose first index is not 0 through
   k_maximum_saved_bodies - 1. The single body of a character has the index -1. */
void __fastcall physlib_component_body_states_get(s_physlib_component *component, s_physlib_body_states *states);

/* Gives each body the matrix and velocities saved for its first model body, if there are any. A fixed body takes only
   the matrix. physlib_components.cpp tells when a body can lose the velocities again. */
void __fastcall physlib_component_body_states_set(s_physlib_component *component, s_physlib_body_states const *states);

#endif
