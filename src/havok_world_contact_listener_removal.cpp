// @flags /O2 /GL-
// Havok (third-party physics library): removing a listener from an object's
// listener array at +0xb4; its entry is cleared (the array squeezes out
// cleared entries later), or the entry before the array when it is not
// there.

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

// Clears the entry of a registered contact listener in the world list.
// @retail 0x30c420
void c_havok_world_contact_unsubscription::havok_world_remove_contact_listener(c_havok_world_contact_listener *listener)
{
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}
