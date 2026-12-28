// @flags /O2 /GL-
// These routines detach a contact observer and copy the current entity settings into a description.
#include "havok_world_object_descriptions.h"
#include "havok_components.h"

struct s_havok_entity_observer_array
{
	c_havok_entity_observer **data;
	int size;
	int capacity_and_flags; // The high bit marks storage the array does not own.

	int index_of(c_havok_entity_observer *listener) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == listener)
			{
				return i;
			}
		}
		return NONE;
	}
};

struct s_havok_entity_observer_view
{
	char unknown0[0x60];
	s_havok_entity_observer_array listeners;
};

// Takes a contact observer off the body's list by clearing its slot, without shifting the other listeners.
// An observer is a contact listener that havok_body_add_contact_listener put on the list. It hears when the body's
// contacts are added, updated or removed. The caller must supply a registered observer.
// A failed lookup returns -1, so the original code writes just before the array.
// @retail 0x30bd50
void c_physics_body_island_view::entity_observer_detach(c_havok_entity_observer *listener)
{
	// The island view ends before the contact listener array.
	s_havok_entity_observer_array &listeners = ((s_havok_entity_observer_view *)this)->listeners;
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}

// Copies the entity's world object settings, material kind and contact report delay into a description.
// The description must start with an empty property list because the world object appends its properties.
// @retail 0x30bd90
void c_havok_entity_configuration::havok_entity_get_description(s_havok_entity_description *description) const
{
	havok_world_object_get_description(description);
	description->material_kind = material_kind;
	description->contact_report_delay = contact_report_delay;
}
