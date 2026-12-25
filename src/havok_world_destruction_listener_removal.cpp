// @flags /O2 /GL-
// A listener can stop receiving world destruction events by clearing its slot.
// The notification loop skips empty slots and closes the gaps after the callbacks finish.

class c_havok_world_listener_list
{
public:
	char unknown0[0x6c];
	void **entries;
	int entry_count;

	int find(void *entry) const
	{
		for (int i = 0; i < entry_count; i++)
		{
			if (entries[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void detach(void *callback);
};

// The callback must be registered. A failed lookup returns -1, so the write would clear
// the pointer just before the array.
// @retail 0x30c470
void c_havok_world_listener_list::detach(void *callback)
{
	entries[find(callback)] = 0;
}
