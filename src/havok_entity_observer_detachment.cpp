// @flags /O2 /GL-
// These routines detach a contact observer and copy the current entity settings into a description.
#include "havok_world_object_descriptions.h"

class c_havok_entity_observer;

struct s_havok_entity_observer_array
{
	c_havok_entity_observer **data;
	int size;
	int capacity;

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

class c_physics_body_island_view
{
public:
	void entity_observer_detach(c_havok_entity_observer *listener);
};

// Detachment clears the slot in place. The caller must supply a registered observer.
// A failed lookup returns -1, which makes the write fall one slot before the array.
// @retail 0x30bd50
void c_physics_body_island_view::entity_observer_detach(c_havok_entity_observer *listener)
{
	s_havok_entity_observer_array &listeners = ((s_havok_entity_observer_view *)this)->listeners;
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}

// Start with an empty property list. The world object appends its properties before
// the entity supplies its material kind and contact delay in ticks.
// @retail 0x30bd90
void c_havok_entity_configuration::havok_entity_get_description(s_havok_entity_description *description) const
{
	havok_world_object_get_description(description);
	description->material_kind = material_kind;
	description->contact_delay_ticks = contact_delay_ticks;
}
