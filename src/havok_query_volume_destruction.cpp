// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroying an object that tells its
// listeners it is going.
#include "listened_object_315950.h"
#include "placed_shape_312800.h"

// Notifies the remaining listeners in reverse order when a query volume is destroyed.
// @retail 0x315950
c_havok_observed_query_volume::~c_havok_observed_query_volume()
{
	// The count is read once into a named local; the index starts one below it.
	int const size = listeners.size;
	for (int i = size - 1; i >= 0; i--)
	{
		c_havok_volume_destruction_listener *listener = listeners.data[i];
		if (listener)
		{
			listener->object_destroyed(this);
		}
	}
}

struct s_havok_volume_class;
s_havok_volume_class *__cdecl havok_query_volume_get_class();

void *c_havok_observed_query_volume::v3()
{
	return havok_query_volume_get_class();
}

#if GAME_BUILD // the slot listened_object_315950.h declares for the whole game
void callback_empty();

void c_havok_observed_query_volume::slot_9()
{
	callback_empty();
}
#endif

// The last registered listener receives the first notification. Member
// destruction then returns the two arrays, followed by the held shape.
c_havok_overlap_volume::~c_havok_overlap_volume()
{
	int const count = destruction_listeners.size;
	for (int i = count - 1; i >= 0; --i)
	{
		c_havok_volume_destruction_listener *listener = destruction_listeners.data[i];
		if (listener)
			listener->object_destroyed(this);
	}
}

c_havok_placed_query_shape::~c_havok_placed_query_shape()
{
}
