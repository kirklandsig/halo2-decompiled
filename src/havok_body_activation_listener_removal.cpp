// @flags /O2 /GL-
// Taking a listener for activation and deactivation off a rigid body. Havok is a third-party physics library.

class c_havok_body_activation_listeners
{
public:
	char unknown0[0x70];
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

	void havok_body_remove_activation_listener(void *listener);
};

// Clears the listener's slot and leaves the length of the list as it is. For a listener that is not in the
// list the original writes the zero into the word before the list.
// @retail 0x30bd10
void c_havok_body_activation_listeners::havok_body_remove_activation_listener(void *listener)
{
	entries[find(listener)] = 0;
}
