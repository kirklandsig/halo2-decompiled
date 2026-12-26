// @flags /O2 /GL-
// Query volumes notify listeners when bodies leave. A box volume also saves its two
// corners along with the world object's collision settings and properties.
#include "havok_world_object_descriptions.h"
#include <xmmintrin.h>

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

class c_havok_volume_overlap_list
{
public:
	char unknown0[0x3c];
	c_havok_overlap_removal_listener **listeners;
	int listener_count;

	void havok_volume_notify_body_removal(long value, s_havok_overlap_membership_flag flag);
};

// Listeners run in reverse registration order before removal. They can receive a removal
// for a body they rejected on entry, in which case the membership flag is false.
// @retail 0x30af80
void c_havok_volume_overlap_list::havok_volume_notify_body_removal(long body, s_havok_overlap_membership_flag was_present)
{
	s_havok_volume_removal_event event;
	event.value = body;
	event.source = this;
	event.flag = was_present.value;
	for (int i = listener_count - 1; i >= 0; i--)
	{
		c_havok_overlap_removal_listener *listener = listeners[i];
		if (listener)
		{
			listener->notify(&event);
		}
	}
}

struct s_havok_bounds_volume_description : s_havok_world_object_description
{
	char unknown18[0x20 - 0x18];
	__m128 minimum;
	__m128 maximum;
};

class c_havok_bounds_volume_snapshot : public c_havok_object_property_view
{
public:
	char unknown3c[0x60 - 0x3c];
	__m128 minimum;
	__m128 maximum;

	void havok_bounds_volume_get_description(s_havok_bounds_volume_description *description) const;
};

// The description needs an empty property list because havok_world_object_get_description
// appends the volume's properties to it.
// @retail 0x30afc0
void c_havok_bounds_volume_snapshot::havok_bounds_volume_get_description(s_havok_bounds_volume_description *description) const
{
	havok_world_object_get_description(description);
	description->minimum = minimum;
	description->maximum = maximum;
}
