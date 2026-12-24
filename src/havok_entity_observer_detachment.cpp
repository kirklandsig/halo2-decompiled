// @flags /O2 /GL-
// Havok (third-party physics library): removing a listener from an entity's
// listener array; its entry is cleared (the array squeezes out cleared
// entries later), or the entry before the array when it is not there.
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
		return -1;
	}
};

struct s_havok_entity_observer_view
{
	char unknown0[0x60];
	s_havok_entity_observer_array listeners;
};

// the declaration game code calls (include/havok_components.h)
class c_physics_body_island_view
{
public:
	void entity_observer_detach(c_havok_entity_observer *listener);
};

// @retail 0x30bd50
void c_physics_body_island_view::entity_observer_detach(c_havok_entity_observer *listener)
{
	s_havok_entity_observer_array &listeners = ((s_havok_entity_observer_view *)this)->listeners;
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}

// fills the description from the object, with the byte and the word it adds
// @retail 0x30bd90
void c_havok_entity_configuration::havok_entity_get_description(s_havok_entity_description *description) const
{
	havok_world_object_get_description(description);
	description->material_kind = material_kind;
	description->contact_delay_ticks = contact_delay_ticks;
}
