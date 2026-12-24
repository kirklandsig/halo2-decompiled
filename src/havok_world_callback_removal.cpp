// @flags /O2 /GL-
// The physics world keeps a list of callbacks for islands that wake up or go to sleep.
// Clearing a slot lets a callback leave the list while the world is notifying listeners.

class c_world_callback_registration
{
public:
	char unknown0[0x78];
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

	void remove(void *callback);
};

// The callback must be registered. A failed search returns -1 and clears the slot before the array.
// @retail 0x30c3e0
void c_world_callback_registration::remove(void *callback)
{
	entries[find(callback)] = 0;
}
