// @flags /O2 /GL-
// Havok (third-party physics library): sends a two-argument event (the world
// and a value) to every listener of one of the world's listener arrays,
// last first, then squeezes out the listeners that removed themselves.

class c_havok_post_collision_listener
{
public:
	virtual void slot0(void *world, void *value) = 0;
	virtual void slot1(void *world, void *value) = 0;
};

struct s_havok_post_collision_listeners
{
	c_havok_post_collision_listener **data;
	int size;
	int capacity;
};

struct s_havok_post_collision_world
{
	char unknown0[0x90];
	s_havok_post_collision_listeners post_collision_listeners;
};

// Passes the world and step to listeners after collision detection and removes cleared entries.
// @retail 0x3187a0
void __cdecl havok_world_notify_post_collision(s_havok_post_collision_world *world, void *value)
{
	s_havok_post_collision_listeners &array = world->post_collision_listeners;
	for (int i = array.size - 1; i >= 0; i--)
	{
		c_havok_post_collision_listener *listener = array.data[i];
		if (listener)
		{
			listener->slot1(world, value);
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
