// @flags /O2 /GL-
// Havok (third-party physics library): removing a value from a list by
// moving the last one into its place, after telling the listeners whether
// it was there.

#include "havok_bounds_volume.h"

class c_havok_overlap_removal_listener;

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


class c_havok_volume_overlap_list
{
public:
	char unknown0[0x3c];
	c_havok_overlap_removal_listener **listeners;
	int listener_count;
	char unknown44[0x3c];
	long *values;
	int count;

	void havok_volume_notify_body_removal(long value, s_havok_overlap_membership_flag flag);
	void havok_bounds_volume_remove_body(long value);

	int havok_bounds_volume_find_body(long value) const
	{
		int n = count;
		for (int i = 0; i < n; i++)
		{
			if (values[i] == value)
			{
				return i;
			}
		}
		return -1;
	}
};

// Notifies listeners of the departure and replaces the departing body with the last entry if present.
// @retail 0x30b0a0
void c_havok_volume_overlap_list::havok_bounds_volume_remove_body(long value)
{
	int index = havok_bounds_volume_find_body(value);
	havok_volume_notify_body_removal(value, s_havok_overlap_membership_flag(index >= 0));
	if (index >= 0)
	{
		count--;
		values[index] = values[count];
	}
}

void c_contact_query_bounds_volume::remove_body(void *body)
{
	((c_havok_volume_overlap_list *)this)->havok_bounds_volume_remove_body((long)body);
}
