// @flags /O2 /GL-
// Sends a two-argument event to every listener of one of a world's listener
// arrays, last first, then squeezes out the listeners that removed
// themselves. Two arrays, at +0x9c and +0xa8, each with its own sender.

class c_havok_island_step_observer
{
public:
	virtual void slot0(void *first, void *second) = 0;
	virtual void slot1(void *first, void *second) = 0;
};

struct s_havok_island_observer_list
{
	c_havok_island_step_observer **data;
	int size;
	int capacity;
};

struct s_havok_island_event_world
{
	char unknown0[0x9c];
	s_havok_island_observer_list post_integration_listeners;
	s_havok_island_observer_list post_collision_listeners;
};

// Notifies listeners after an island integration step and removes cleared entries.
// @retail 0x318830
void __cdecl havok_island_notify_post_integration(s_havok_island_event_world *world, void *first, void *second)
{
	s_havok_island_observer_list &array = world->post_integration_listeners;
	for (int i = array.size - 1; i >= 0; i--)
	{
		c_havok_island_step_observer *listener = array.data[i];
		if (listener)
		{
			listener->slot1(first, second);
		}
	}
	for (int k = array.size - 1; k >= 0; k--)
	{
		if (array.data[k] == 0)
		{
			array.size--;
			for (int j = k; j < array.size; j++)
			{
				array.data[j] = array.data[j + 1];
			}
		}
	}
}

// Notifies listeners after an island collision pass and removes cleared entries.
// @retail 0x3188c0
void __cdecl havok_island_notify_post_collision(s_havok_island_event_world *world, void *first, void *second)
{
	s_havok_island_observer_list &array = world->post_collision_listeners;
	for (int i = array.size - 1; i >= 0; i--)
	{
		c_havok_island_step_observer *listener = array.data[i];
		if (listener)
		{
			listener->slot1(first, second);
		}
	}
	for (int k = array.size - 1; k >= 0; k--)
	{
		if (array.data[k] == 0)
		{
			array.size--;
			for (int j = k; j < array.size; j++)
			{
				array.data[j] = array.data[j + 1];
			}
		}
	}
}
