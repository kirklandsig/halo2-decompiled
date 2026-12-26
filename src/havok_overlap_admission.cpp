// @flags /O2 /GL-
// Volume listeners decide whether to reject a body that overlaps the volume.

#include "havok_overlap_listeners.h"

struct s_havok_overlap_admission_event
{
	c_havok_overlap_admission_query *source;
	long value;
	char flag;
	int answer;
};

class c_havok_overlap_admission_listener
{
public:
	virtual void ask(s_havok_overlap_admission_event *event) = 0;
};

// Only duplicates found by the caller's optional check start out rejected. Listeners run from last
// to first and can each change the answer. The caller still skips any duplicate it found.
// @retail 0x30af20
int c_havok_overlap_admission_query::havok_volume_is_overlap_rejected(long body, s_havok_prior_overlap_flag already_present)
{
	s_havok_overlap_admission_event event;
	event.value = body;
	event.source = this;
	event.flag = already_present.value;
	event.answer = already_present.value != 0;
	for (int i = listener_count - 1; i >= 0; i--)
	{
		c_havok_overlap_admission_listener *listener = listeners[i];
		if (listener)
		{
			listener->ask(&event);
		}
	}
	return event.answer;
}
