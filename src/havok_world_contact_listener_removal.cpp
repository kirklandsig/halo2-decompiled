// @flags /O2 /GL-
// Contact listeners can leave the world list during a callback. The world skips cleared
// slots and compacts the list after it finishes sending the event.

class c_havok_world_contact_listener;

struct s_havok_world_contact_listeners
{
	c_havok_world_contact_listener **data;
	int size;
	int capacity;

	int index_of(c_havok_world_contact_listener *listener) const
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

class c_havok_world_contact_unsubscription
{
public:
	char unknown0[0xb4];
	s_havok_world_contact_listeners listeners;

	void havok_world_remove_contact_listener(c_havok_world_contact_listener *listener);
};

// The listener must be registered. A missing listener gives index -1, so the write
// clears the slot immediately before the array.
// @retail 0x30c420
void c_havok_world_contact_unsubscription::havok_world_remove_contact_listener(c_havok_world_contact_listener *listener)
{
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}
