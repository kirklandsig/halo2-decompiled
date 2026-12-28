/* Saved world matrices and velocities of the rigid bodies in an object's physics component. Damage saves them
   before it breaks off pieces or rebuilds the component. It then applies them to the pieces and the rebuilt bodies. */

#ifndef HAVOK_BODY_STATES_H
#define HAVOK_BODY_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_havok_component;

#define k_maximum_saved_bodies 64

/* One entry for each saved rigid body of the component. Such a body can combine several model bodies, the rigid
   bodies listed in the physics model. The index of its first model body selects its entry in the three arrays and
   its bit in valid. A set bit marks an entry that was saved. */
struct s_havok_body_states
{
	dword valid[k_maximum_saved_bodies / 32]; /* 32 bits to a dword */
	transform4x3f matrices[k_maximum_saved_bodies];
	vector3f linear_velocities[k_maximum_saved_bodies];
	vector3f angular_velocities[k_maximum_saved_bodies];
};

CHECK_SIZE(s_havok_body_states, 0x1308);

/* Clears valid and saves the matrix and velocities of the component's rigid bodies.
   Skips a body without model bodies or with a first index of k_maximum_saved_bodies or more. */
void __fastcall havok_component_body_states_get(s_havok_component *component, s_havok_body_states *states);

/* Applies each valid entry to the component's body with that first model body. Skips the same bodies. */
void __fastcall havok_component_body_states_set(s_havok_component *component, s_havok_body_states const *states);

#endif
