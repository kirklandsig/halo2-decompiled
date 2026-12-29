// @flags /O2 /GL-
// Volume listeners decide whether to reject a body that overlaps the volume.

#include "physlib_overlap_listeners.h"

// body is the address of the entering body. already_present says whether the caller found it on the list.
// Each listener can set or clear rejected. The caller still skips a known duplicate.
struct s_physlib_overlap_admission_event
{
	c_physlib_overlap_admission_query *source;
	long body;
	char already_present;
	int rejected;
};

class c_physlib_overlap_admission_listener
{
public:
	virtual void ask(s_physlib_overlap_admission_event *event) = 0;
};

// Asks every listener whether to reject the body and returns the final answer, nonzero to reject.
// Only duplicates found by the caller's optional check start out rejected. Listeners run from last
// to first and can each change the answer. The caller still skips any duplicate it found.
// @retail 0x30af20
int c_physlib_overlap_admission_query::physlib_volume_is_overlap_rejected(long body, s_physlib_prior_overlap_flag already_present)
{
	s_physlib_overlap_admission_event event;
	event.body = body;
	event.source = this;
	event.already_present = already_present.value;
	event.rejected = already_present.value != 0;
	for (int i = listener_count - 1; i >= 0; i--)
	{
		c_physlib_overlap_admission_listener *listener = listeners[i];
		if (listener)
		{
			listener->ask(&event);
		}
	}
	return event.rejected;
}
