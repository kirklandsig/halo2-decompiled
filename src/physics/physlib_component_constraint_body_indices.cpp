// @flags /O2 /Gr
/* The two rigid bodies that a joint of a physics component connects. */

#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_component_constraint_body_indices.h"

// Writes each body's index within its own component to body_index_a and body_index_b for the joint
// at constraint_index. A component index of NONE on the second body gives body_index_b = NONE for
// a world joint. A missing property reads as zero, so it does not by itself identify a world joint.
// @retail 0x0dc3a0
void physlib_component_constraint_body_indices_get(
	s_physlib_component const *component,
	long constraint_index,
	long *body_index_a,
	long *body_index_b)
{
	s_physlib_component_constraint const *component_constraint = &component->constraints.data[constraint_index];
	c_physlib_entity_view *entity_a = component_constraint->constraint->entity_a;
	c_physlib_entity_view *entity_b = component_constraint->constraint->entity_b;

	*body_index_a = physlib_entity_property_get(entity_a, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	if (physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_COMPONENT_INDEX) != NONE)
	{
		*body_index_b = physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	}
	else
	{
		*body_index_b = NONE;
	}
}
