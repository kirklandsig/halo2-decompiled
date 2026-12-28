// @flags /O2 /GL-
// Physics bodies keep separate lists for constraints, activation listeners and contact observers.
// The entity description also controls the material kind and the delay between contact reports.
#include "havok_growable_array.h"
#include "havok_world_object_descriptions.h"

#include "havok_constraint_entities.h"

// Registers the constraint to receive notifications when the entity leaves the world or is destroyed.
// The list stores the constraint itself. The callbacks use its second base interface.
// @retail 0x30bdc0
void c_havok_entity_constraint_list::havok_entity_add_constraint_listener(long constraint)
{
	constraints.append(constraint);
}

// Registers a listener for the events of the body falling asleep and waking up.
// @retail 0x30be00
void s_havok_body_activation_registration_view::havok_body_add_activation_listener(void *listener)
{
	listeners.append(listener);
}

// Registers an observer of the body's contacts. It hears of contacts added, removed and updated.
// @retail 0x30be40
void s_havok_body_observer_list::havok_body_add_contact_listener(long listener)
{
	contact_listeners.append(listener);
}

// Applies a description's settings to the entity. The world object's properties come first, then the material
// kind and the number of contact processing calls to skip between reports.
// @retail 0x30be80
void c_havok_entity_configuration::havok_entity_apply_description(s_havok_entity_description const *description)
{
	havok_world_object_apply_properties(description);
	material_kind = description->material_kind;
	contact_report_delay = description->contact_report_delay;
}
