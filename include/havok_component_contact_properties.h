/* The two rigid bodies that a joint of a physics component connects. */

#ifndef HAVOK_COMPONENT_CONTACT_PROPERTIES_H
#define HAVOK_COMPONENT_CONTACT_PROPERTIES_H

struct s_havok_component;

/* Returns the body indices within their components for the joint at contact_index. */
void __fastcall havok_component_contact_properties_get(
	s_havok_component const *component, long contact_index, long *property_a, long *property_b);

#endif
