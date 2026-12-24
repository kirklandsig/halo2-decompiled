// @flags /O2 /GL-
// Havok (third-party physics library): telling an object's listeners, from
// the last, about an event, squeezing out the cleared entries, and then
// telling the listener kept at +0xc0.

struct s_havok_post_simulation_event;

class c_havok_post_simulation_listener
{
public:
	virtual void slot_0() {}
	virtual void notify(struct s_havok_saved_motion_slot *source, s_havok_post_simulation_event *event) {}
};

struct s_havok_post_simulation_listeners
{
	c_havok_post_simulation_listener **data;
	int size;

	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

struct s_havok_saved_motion_slot
{
	char unknown0[0x84];
	s_havok_post_simulation_listeners listeners;

	long havok_get_saved_dynamic_motion() const;
};

// Notifies world listeners after simulation, removes cleared entries and calls the final listener.
// @retail 0x318700
void __cdecl havok_world_notify_post_simulation(s_havok_saved_motion_slot *source, s_havok_post_simulation_event *event)
{
	int i;
	for (i = source->listeners.size - 1; i >= 0; i--)
	{
		c_havok_post_simulation_listener *listener = source->listeners.data[i];
		if (listener)
		{
			listener->notify(source, event);
		}
	}
	for (i = source->listeners.size - 1; i >= 0; i--)
	{
		if (source->listeners.data[i] == 0)
		{
			source->listeners.remove_at_ordered(i);
		}
	}
	c_havok_post_simulation_listener *last = (c_havok_post_simulation_listener *)source->havok_get_saved_dynamic_motion();
	if (last)
	{
		last->notify(source, event);
	}
}
