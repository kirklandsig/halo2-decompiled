// @flags /O2 /GL-
#include "havok_transform_query_volume.h"
// Havok (third-party physics library): taking an entry out of an object's
// list (its last entry fills the gap), telling every listener whether it was
// there; entries whose first word is zero are ignored.

class c_havok_volume_overlap_list;

struct s_havok_overlap_membership_flag
{
	bool value;

	s_havok_overlap_membership_flag(bool value_)
	{
		value = value_;
	}
	s_havok_overlap_membership_flag(s_havok_overlap_membership_flag const &other)
	{
		value = other.value;
	}
};

struct s_havok_volume_removal_event
{
	c_havok_volume_overlap_list *source;
	long value;
	bool flag;
};

class c_havok_overlap_removal_listener
{
public:
	virtual void slot0() = 0;
	virtual void notify(s_havok_volume_removal_event *event) = 0;
};

struct s_havok_departing_volume_body
{
	long geometry;
};

class c_havok_volume_overlap_list
{
public:
	char unknown0[0x3c];
	c_havok_overlap_removal_listener **listeners;
	int listener_count;
	char unknown44[0x7c];
	s_havok_departing_volume_body **entries;
	int entry_count;

	void havok_volume_notify_body_removal(long value, s_havok_overlap_membership_flag flag);

	void tell_listeners(long value, bool flag)
	{
		s_havok_volume_removal_event event;
		event.value = value;
		event.source = this;
		event.flag = flag;
		for (int i = listener_count - 1; i >= 0; i--)
		{
			c_havok_overlap_removal_listener *listener = listeners[i];
			if (listener)
			{
				listener->notify(&event);
			}
		}
	}

	void havok_transform_volume_remove_body(s_havok_departing_volume_body *entry);
};

// Ignores shapeless bodies and notifies listeners whether the departing body was in the list before removal.
// @retail 0x30ba20
void c_havok_volume_overlap_list::havok_transform_volume_remove_body(s_havok_departing_volume_body *entry)
{
	if (entry->geometry == 0)
	{
		return;
	}
	for (int i = entry_count - 1; i >= 0; i--)
	{
		if (entries[i] == entry)
		{
			havok_volume_notify_body_removal((long)entry, s_havok_overlap_membership_flag(true));
			entry_count--;
			entries[i] = entries[entry_count];
			return;
		}
	}
	tell_listeners((long)entry, false);
}

void c_contact_query_transform_volume::remove_body(void *entry)
{
	((c_havok_volume_overlap_list *)this)->havok_transform_volume_remove_body((s_havok_departing_volume_body *)entry);
}
