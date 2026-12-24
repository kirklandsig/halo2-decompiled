// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroying an object that tells its
// listeners it is going.
#include "listened_object_315950.h"
#include "placed_shape_312800.h"

// @retail 0x315950
class_315950::~class_315950()
{
	// The count is read once into a named local; the index starts one below it.
	int const size = listeners.size;
	for (int i = size - 1; i >= 0; i--)
	{
		listener_315950 *listener = listeners.data[i];
		if (listener)
		{
			listener->object_destroyed(this);
		}
	}
}

struct object_480af0;
object_480af0 *__cdecl function_315b70();

void *class_315950::v3()
{
	return function_315b70();
}

#if GAME_BUILD // the slot listened_object_315950.h declares for the whole game
void function_175f40();

void class_315950::slot_9()
{
	function_175f40();
}
#endif

// The last registered listener receives the first notification. Member
// destruction then returns the two arrays, followed by the held shape.
overlapped_312800::~overlapped_312800()
{
	int const count = field_48.size;
	for (int i = count - 1; i >= 0; --i)
	{
		listener_315950 *listener = field_48.data[i];
		if (listener)
			listener->object_destroyed(this);
	}
}

placed_shape_312800::~placed_shape_312800()
{
}
