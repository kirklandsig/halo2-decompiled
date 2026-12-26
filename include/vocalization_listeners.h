/* Actors who hear a line can receive a report. The subject can look back at the speaker and answer. */

#ifndef VOCALIZATION_LISTENERS_H
#define VOCALIZATION_LISTENERS_H

/* Does nothing while AI is inactive. A queued line marks its listeners notified and tries to arrange a reply.
   The event in context_data (an s_vocalization_context) takes precedence over the line's report and can
   still reach listeners when both line_type and record_index are NONE. */
void __stdcall vocalization_notify_listeners(
	short line_type, long record_index, long speaker_index, void *context_data);

#endif
