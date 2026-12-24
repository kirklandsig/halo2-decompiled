// @flags /O2 /GL-
// Disabling the contact threshold frees the world's listener. Waking a body cancels sleep
// requests for that body. Requests from other bodies in the same island remain queued.
#include "havok_referenced_objects.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_world_contact_listener
{
public:
	virtual void slot_0() {}
};

class c_havok_world_contact_unsubscription
{
public:
	void havok_world_remove_contact_listener(c_havok_world_contact_listener *listener);
};

class c_havok_owned_contact_listener : public c_havok_referenced_object, public c_havok_world_contact_listener
{
};

class s_havok_world_settings;
class s_havok_world_option;

class c_havok_world
{
public:
	char unknown0[0x23e];
	char is_contact_threshold_enabled;
	char unknown23f;
	bool is_listener_registered;
	char unknown241[0x13];
	c_havok_owned_contact_listener *contact_threshold_listener;

	void havok_world_disable_contact_threshold();
};

// The world can create the listener without registering it. Only a registered listener has
// a slot in the contact list to clear before deletion.
// @retail 0x30c500
void c_havok_world::havok_world_disable_contact_threshold()
{
	if (is_contact_threshold_enabled == 1)
	{
		is_contact_threshold_enabled = 0;
		if (is_listener_registered)
		{
			((c_havok_world_contact_unsubscription *)this)->havok_world_remove_contact_listener(contact_threshold_listener);
			is_listener_registered = false;
		}
		delete contact_threshold_listener;
		contact_threshold_listener = 0;
	}
}

class c_havok_pending_body_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

struct s_havok_pending_deactivation_list
{
	c_havok_referenced_object **data;
	int size;

	int index_of(c_havok_referenced_object *entry) const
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

	void fill_from_last(int index)
	{
		size--;
		data[index] = data[size];
	}
};

class c_havok_island_deactivation_queue
{
public:
	char unknown0[0x108];
	s_havok_pending_deactivation_list entries;

	void havok_world_cancel_body_deactivation(c_havok_referenced_object *entry);
};

// Each cancelled request releases one reference to the body. The loop advances past the
// replacement slot, so a duplicate request moved into that slot can survive.
// @retail 0x30c560
void c_havok_island_deactivation_queue::havok_world_cancel_body_deactivation(c_havok_referenced_object *entry)
{
	for (int i = 0; i < entries.size; i++)
	{
		if (entries.data[i] == entry)
		{
			// The second search starts at the front to match the original's code.
			entries.fill_from_last(entries.index_of(entry));
			entry->reference_count--;
			if (entry->reference_count == 0)
			{
				if (havok_object_is_cache_resident((long)entry))
				{
					entry->reference_count = 1;
				}
				else
				{
					((c_havok_pending_body_reference *)entry)->destroy(1);
				}
			}
		}
	}
}
