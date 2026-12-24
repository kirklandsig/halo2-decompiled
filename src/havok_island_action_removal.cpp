// @flags /O2 /GL-
// Havok (third-party physics library): takes an entry off an object's list,
// clears the entry's owner field and marks the list changed.

struct s_havok_detachable_island_action
{
	char pad_0[0x10];
	void *owner;
};

struct s_havok_ordered_island_actions
{
	s_havok_detachable_island_action **data;
	long size;
	long capacity;

	int index_of(s_havok_detachable_island_action const *entry) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void erase_slot(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

class c_havok_island_action_remover
{
public:
	char pad_0[0x28];
	bool changed;
	char pad_29[0x23];
	s_havok_ordered_island_actions entries;

	void havok_island_remove_action(s_havok_detachable_island_action *entry);
};

// Takes an action off the list of its island, clears its owner and marks the island changed.
// @retail 0x3169c0
void c_havok_island_action_remover::havok_island_remove_action(s_havok_detachable_island_action *entry)
{
	entries.erase_slot(entries.index_of(entry));
	entry->owner = 0;
	changed = true;
}
