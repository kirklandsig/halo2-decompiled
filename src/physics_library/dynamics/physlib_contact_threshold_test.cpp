// @flags /O2 /GL-
// The listener flags a new contact for rejection when its signed separation falls below the threshold.

#include "contact_threshold_listener.h"
#include "physlib_constraint_manager.h"

// Flags a contact for rejection if its signed separation falls below the threshold and records the rejection
// on the listener. A contact exactly at the threshold passes this test.
// @retail 0x30c4d0
void c_physlib_contact_threshold_test::physlib_contact_reject_below_threshold(s_physlib_constraint_contact_event *event)
{
	if (event->point->position.m128_f32[3] < threshold)
	{
		rejection_state = _contact_threshold_state_rejected;
		event->rejected = _contact_event_rejected;
	}
}
