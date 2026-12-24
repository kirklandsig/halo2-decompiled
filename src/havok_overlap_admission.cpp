// @flags /O2 /GL-
// Havok (third-party physics library): asking every listener, from the last,
// about an event; each may change the answer, which starts as the flag.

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

// Asks listeners in reverse order whether to reject the incoming body and returns their final decision.
// @retail 0x30af20
int c_havok_overlap_admission_query::havok_volume_is_overlap_rejected(long value, s_havok_prior_overlap_flag flag)
{
	s_havok_overlap_admission_event event;
	event.value = value;
	event.source = this;
	event.flag = flag.value;
	event.answer = flag.value != 0;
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
