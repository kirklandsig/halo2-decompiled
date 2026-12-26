// @flags /O2 /Ob1 /arch:SSE /Gr
/* Network streams retire old sequence numbers from a circular buffer. */

#include "network_streams.h"
#include "sequence_window.h"

// Retires entries through sequence, inclusive. If the advance exceeds the number of entries,
// only the lower bound moves. The buffer keeps its head and count.
// @retail 0x1a4840
void sequence_window_advance_to(s_sequence_window *window, long sequence)
{
	long advance = sequence - window->last_retired;

	if (advance > 0)
	{
		if (window->count >= advance)
		{
			window->head = (window->head + advance) % window->size;
			window->count -= advance;
		}
		window->last_retired = sequence;
	}
}
