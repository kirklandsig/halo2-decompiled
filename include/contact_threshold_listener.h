#ifndef CONTACT_THRESHOLD_LISTENER_H
#define CONTACT_THRESHOLD_LISTENER_H
#include "reference_base_318970.h"
#include <stddef.h>

struct s_havok_contact_threshold_event;

// The allocation records its size before construction. The listener leaves
// the reference-count word in place.
class c_havok_listener_reference : public c_havok_reference_base
{
public:
	c_havok_listener_reference() : c_havok_reference_base(count_untouched) {}
};

class c_havok_contact_event_interface
{
public:
	virtual void havok_contact_reject_below_threshold(s_havok_contact_threshold_event *event) = 0;
	virtual void slot_1(void *event) = 0;
};

// The event receives the secondary subobject at +8. Its state occupies
// the last two words of the allocation.
class __declspec(novtable) c_havok_contact_threshold_test : public c_havok_contact_event_interface
{
public:
	virtual void havok_contact_reject_below_threshold(s_havok_contact_threshold_event *event);
	virtual void slot_1(void *event) {}
	virtual void slot_2(void *event) = 0;

	long field_4;
	float threshold;
};

class c_havok_contact_threshold_listener : public c_havok_listener_reference, public c_havok_contact_threshold_test
{
public:
	REFERENCED_NEW_2D88A0(4)
	c_havok_contact_threshold_listener();
	virtual void slot_2(void *event) {}
};

typedef char assert_threshold_listener_size[sizeof(c_havok_contact_threshold_listener) == 0x14 ? 1 : -1];
typedef char assert_threshold_listener_state[offsetof(c_havok_contact_threshold_listener, field_4) == 0xc ? 1 : -1];
typedef char assert_threshold_listener_threshold[offsetof(c_havok_contact_threshold_listener, threshold) == 0x10 ? 1 : -1];

#endif
