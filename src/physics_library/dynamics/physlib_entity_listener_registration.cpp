// @flags /O2 /GL-
// Physics bodies keep separate lists for constraints, activation listeners and contact observers.
// The entity description also controls the response type and the delay between contact reports.
#include "physlib_growable_array.h"
#include "physlib_world_object_descriptions.h"

#include "physlib_constraint_entities.h"

// Registers the constraint to receive notifications when the entity leaves the world or is destroyed.
// The list stores the address of the whole constraint. The callbacks use its second base class,
// s_physlib_constraint_interface in physlib_constraint_types.h.
// @retail 0x30bdc0
void c_physlib_entity_constraint_list::physlib_entity_add_constraint_listener(long constraint)
{
	constraints.append(constraint);
}

// Registers a listener for the events of the body falling asleep and waking up.
// @retail 0x30be00
void s_physlib_body_activation_registration_view::physlib_body_add_activation_listener(void *listener)
{
	listeners.append(listener);
}

// Registers an observer of the body's contacts. It hears of contacts added, removed and updated.
// @retail 0x30be40
void s_physlib_body_observer_list::physlib_body_add_contact_listener(long listener)
{
	contact_listeners.append(listener);
}

// Applies the description's collision filter and properties, then the contact response type
// and the number of contact processing calls to skip between reports.
// @retail 0x30be80
void c_physlib_entity_configuration::physlib_entity_apply_description(s_physlib_entity_description const *description)
{
	physlib_world_object_apply_properties(description);
	response_type = description->response_type;
	contact_report_delay = description->contact_report_delay;
}
