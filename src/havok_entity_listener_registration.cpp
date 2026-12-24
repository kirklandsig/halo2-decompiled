// @flags /O2 /GL-
// Havok (third-party physics library): three objects that each add a word to
// one of their lists.
#include "havok_growable_array.h"
#include "havok_world_object_descriptions.h"

#include "havok_constraint_entities.h"

ELEMENTS_2D91D0(s_havok_contact_listener_array, void *);

// Appends a constraint to the list of objects listening for removal or destruction of the entity.
// @retail 0x30bdc0
void c_havok_entity_listener_list::havok_entity_add_constraint_listener(long value)
{
	words.append(value);
}

struct s_havok_body_contact_listeners
{
	char unknown0[0x70];
	s_havok_contact_listener_array pointers;

	void havok_body_add_activation_listener(void *arg_0);
};

// Adds a listener for changes in the activation state of the body.
// @retail 0x30be00
void s_havok_body_contact_listeners::havok_body_add_activation_listener(void *arg_0)
{
	pointers.append(arg_0);
}

struct s_havok_body_observer_list
{
	char unknown0[0x60];
	entity_listener_array words;

	void havok_body_add_contact_listener(long value);
};

// Adds an observer for contact additions, removals and updates on the body.
// @retail 0x30be40
void s_havok_body_observer_list::havok_body_add_contact_listener(long value)
{
	words.append(value);
}

// sets the object from the description, with the byte and the word it adds
// @retail 0x30be80
void c_havok_entity_configuration::havok_entity_apply_description(s_havok_entity_description const *description)
{
	havok_world_object_apply_properties(description);
	material_kind = description->material_kind;
	contact_delay_ticks = description->contact_delay_ticks;
}
