// @flags /O2 /GL-
// The listener rejects new contacts whose signed separation falls below a threshold.
// It combines a reference count with the event interface that the world calls.
// Construction leaves the reference count, rejection state and threshold untouched.
// The search in physlib_contact_time_search.cpp sets the rejection state and threshold.

#include "contact_threshold_listener.h"

// @retail 0x30c4b0
c_physlib_contact_threshold_listener::c_physlib_contact_threshold_listener()
{
}
