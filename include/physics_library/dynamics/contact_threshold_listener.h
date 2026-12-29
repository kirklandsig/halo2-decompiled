/* This listener rejects new contacts whose signed separation falls below a threshold, and records that it did.
   The physics world owns it. The search in physlib_contact_time_search.cpp sets the threshold and reads the
   record at each trial time. */

#ifndef CONTACT_THRESHOLD_LISTENER_H
#define CONTACT_THRESHOLD_LISTENER_H

#include "physlib_reference_base.h"
#include "layout_checks.h"

struct s_physlib_constraint_contact_event;

enum e_contact_threshold_state
{
	_contact_threshold_state_rejected = 0,
	_contact_threshold_state_reset = 2
};

/* The listener leaves its reference count as supplied by the allocator. */
class c_physlib_listener_reference : public c_physlib_reference_base
{
public:
	c_physlib_listener_reference() : c_physlib_reference_base(count_untouched) {}
};

/* The world registers this interface as a contact listener when requested.
   These two methods handle contact addition and removal in c_physlib_world_event_listener.
   c_physlib_contact_threshold_test adds the contact update callback in the third slot. */
class c_physlib_contact_event_interface
{
public:
	virtual void physlib_contact_reject_below_threshold(s_physlib_constraint_contact_event *event) = 0;
	virtual void on_contact_removed(void *event) = 0;
};

/* The world holds this part of the listener, eight bytes into the complete object. */
class __declspec(novtable) c_physlib_contact_threshold_test : public c_physlib_contact_event_interface
{
public:
	/* Rejects a contact whose signed separation is below the threshold.
	   Rejection marks both the event and the listener. Equality leaves both unchanged. */
	virtual void physlib_contact_reject_below_threshold(s_physlib_constraint_contact_event *event);
	virtual void on_contact_removed(void *event) {}
	virtual void on_contacts_updated(void *event) = 0;

	long rejection_state; /* An e_contact_threshold_state. It becomes rejected when the listener flags a new contact
	                        below the threshold.
	                        The search for a time when the bodies meet the separation tolerance resets this
	                        before collecting contacts at each trial time. */
	float threshold; /* minimum signed separation in physics world units */
};

/* The world creates one listener when it enables the test. Construction leaves the threshold untouched. */
class c_physlib_contact_threshold_listener : public c_physlib_listener_reference,
	public c_physlib_contact_threshold_test
{
public:
	enum { k_listener_memory_tag = 4 };
	PHYSLIB_REFERENCED_NEW(k_listener_memory_tag)

	c_physlib_contact_threshold_listener();
	virtual void on_contacts_updated(void *event) {}
};

CHECK_SIZE(c_physlib_contact_threshold_listener, 0x14);
CHECK_OFFSET(c_physlib_contact_threshold_listener, rejection_state, 0xc);
CHECK_OFFSET(c_physlib_contact_threshold_listener, threshold, 0x10);

#endif
