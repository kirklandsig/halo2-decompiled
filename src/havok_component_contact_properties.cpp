// @flags /O2 /Gr
/* The two rigid bodies that a joint of a physics component connects. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_component_contact_properties.h"

// Returns the body indices within their components for the joint at contact_index. A component
// index of NONE on the second body gives property_b = NONE for a world joint. A missing property
// reads as zero, so it does not by itself identify a world joint.
// @retail 0x0dc3a0
void havok_component_contact_properties_get(
	s_havok_component const *component,
	long contact_index,
	long *property_a,
	long *property_b)
{
	s_havok_component_element0c const *element = &component->constraints.data[contact_index];
	hkEntity *entity_a = element->contact->entity_a;
	hkEntity *entity_b = element->contact->entity_b;

	*property_a = havok_entity_property_get(entity_a, HAVOK_PROPERTY_2002);
	if (havok_entity_property_get(entity_b, HAVOK_PROPERTY_COMPONENT_INDEX) != NONE)
	{
		*property_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_2002);
	}
	else
	{
		*property_b = NONE;
	}
}
