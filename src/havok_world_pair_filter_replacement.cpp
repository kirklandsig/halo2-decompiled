// @flags /O2 /GL-
// Havok (third-party physics library): replacing the object held at +0x250,
// taking a reference to the new one before dropping the old one's.

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_counted_world_filter
{
public:
	// the deleting destructor, first in the vtable
	virtual void destroy(unsigned int flags) = 0;

	unsigned short memory_size;
	unsigned short reference_count;
};

class c_havok_world
{
public:
	char field_0[0x250];
	c_havok_counted_world_filter *held;

	void havok_world_set_pair_filter(unsigned char *arg_0);
};

// Retains the new body pair filter and releases the previous filter before installing the replacement.
// @retail 0x30c1a0
void c_havok_world::havok_world_set_pair_filter(unsigned char *arg_0)
{
	c_havok_counted_world_filter *object = (c_havok_counted_world_filter *)arg_0;
	object->reference_count++;
	c_havok_counted_world_filter *old = held;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			old->destroy(1);
		}
	}
	held = object;
}
