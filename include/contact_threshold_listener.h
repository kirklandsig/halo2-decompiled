// A listener of the physics world that rejects each new contact whose separation is below a threshold.

#ifndef CONTACT_THRESHOLD_LISTENER_H
#define CONTACT_THRESHOLD_LISTENER_H
#include "havok_reference_base.h"
#include <stddef.h>

struct s_havok_contact_threshold_event;

// The reference-counted part of the listener. Its constructor does not set the reference count.
class c_havok_listener_reference : public c_havok_reference_base
{
public:
	c_havok_listener_reference() : c_havok_reference_base(count_untouched) {}
};

// What the world calls for a contact.
class c_havok_contact_event_interface
{
public:
	virtual void havok_contact_reject_below_threshold(s_havok_contact_threshold_event *event) = 0;
	virtual void slot_1(void *event) = 0;
};

// The part of the listener that the world gets the address of, 8 bytes into the object. field_4 becomes 0
// when a contact is rejected.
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
