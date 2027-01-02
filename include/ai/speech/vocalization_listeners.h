/* Actors who hear a line can receive a report. The subject can look back at the speaker and answer. */

#ifndef VOCALIZATION_LISTENERS_H
#define VOCALIZATION_LISTENERS_H

/* Sends reports to actors who hear them. A team incident bypasses the hearing test.
   A higher-priority gaze takes precedence over looking at the speaker. Queued lines can prompt an animation.
   line_type indexes the dialogue table. record_index identifies a queued line. Either can be NONE.
   Does nothing while AI is inactive. With a queue record, marks the line as notified and
   tries to arrange a reply before testing who can hear the report. A report about the speaker can reach enemies too.
   The event in context_data (an s_vocalization_context) takes precedence over the line's report and can still reach
   listeners when both line_type and record_index are NONE. */
void __stdcall vocalization_notify_listeners(
	short line_type, long record_index, long speaker_index, void *context_data);

#endif
