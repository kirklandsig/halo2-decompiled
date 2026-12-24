// @flags /O2 /GL-
// Havok (third-party physics library): clearing an entry of a list of
// pointers (the entry before the list when the pointer is not in it).

class c_havok_component_removal_view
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

	void havok_body_remove_activation_listener(void *arg_0);
};

// Clears the slot of a registered listener for body activation and deactivation.
// @retail 0x30bd10
void c_havok_component_removal_view::havok_body_remove_activation_listener(void *arg_0)
{
	entries[find(arg_0)] = 0;
}
