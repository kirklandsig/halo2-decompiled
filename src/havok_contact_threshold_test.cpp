// @flags /O2 /GL-
// The listener rejects a new contact when its signed separation falls below the threshold.

#include "contact_threshold_listener.h"

enum e_contact_threshold_state
{
	_contact_threshold_state_rejected = 0
};

enum e_contact_event_status
{
	_contact_event_status_rejected = 1
};

struct s_havok_contact_threshold_source
{
	long field_0;
	long field_4;
	long field_8;
	float value;
};

struct s_havok_contact_threshold_event
{
	char unknown0[0x14];
	s_havok_contact_threshold_source *source;
	long field_18;
	long field_1c;
	long flagged;
};

// Rejection clears rejection_state on the listener. A contact exactly at the threshold passes this test.
// @retail 0x30c4d0
void c_havok_contact_threshold_test::havok_contact_reject_below_threshold(s_havok_contact_threshold_event *event)
{
	if (event->source->value < threshold)
	{
		rejection_state = _contact_threshold_state_rejected;
		event->flagged = _contact_event_status_rejected;
	}
}
