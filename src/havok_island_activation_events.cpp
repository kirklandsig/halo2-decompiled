// @flags /O2 /GL-
// Havok (third-party physics library): telling a world's listeners, then the
// listeners of every entity in a group, about the group (two events, through
// different slots), dropping the listener entries that were cleared.

// a listener of world or entity events, told through slots 1 and 2
class c_havok_island_activation_listener
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1(void *subject) = 0;
	virtual void slot_2(void *subject) = 0;
};

// an array of listener pointers; removing an entry moves the later ones
// down, keeping their order
struct s_havok_activation_listener_array
{
	c_havok_island_activation_listener **data;
	long size;
	unsigned long capacity_and_flags;

	void remove_at_and_copy(long index)
	{
		size--;
		for (long i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

struct s_havok_activation_event_entity
{
	char unknown0[0x70];
	s_havok_activation_listener_array listeners;
};

struct s_havok_activation_event_island
{
	char unknown0[0x3c];
	s_havok_activation_event_entity **entities;
	long count;
};

struct s_havok_activation_event_world
{
	char unknown0[0x78];
	s_havok_activation_listener_array listeners;
};

// Notifies world listeners that an island woke, then notifies each entity and removes cleared entries.
// @retail 0x318540
void __cdecl havok_island_notify_activation(s_havok_activation_event_world *world, s_havok_activation_event_island *group)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_havok_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->slot_1(group);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < group->count; k++)
	{
		s_havok_activation_listener_array &listeners = group->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_havok_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->slot_2(group->entities[k]);
			}
		}
		for (long j = listeners.size - 1; j >= 0; j--)
		{
			if (listeners.data[j] == 0)
			{
				listeners.remove_at_and_copy(j);
			}
		}
	}
}

// as havok_island_notify_activation, through the other slots
// @retail 0x318620
void __cdecl havok_island_notify_deactivation(s_havok_activation_event_world *world, s_havok_activation_event_island *group)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_havok_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->slot_2(group);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < group->count; k++)
	{
		s_havok_activation_listener_array &listeners = group->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_havok_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->slot_1(group->entities[k]);
			}
		}
		for (long j = listeners.size - 1; j >= 0; j--)
		{
			if (listeners.data[j] == 0)
			{
				listeners.remove_at_and_copy(j);
			}
		}
	}
}
