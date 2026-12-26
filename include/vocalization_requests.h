/* A spoken line can prompt a direct answer or trigger another dialogue event for its listener. */

#ifndef VOCALIZATION_REQUESTS_H
#define VOCALIZATION_REQUESTS_H

struct s_vocalization_selection;

/* record_index identifies the queued line being answered. listener_index is its subject or NONE.
   Draw from the first line type with candidates, trying the spoken line before its parents.
   A queued reply requests the parent's scheduled end, including its pause, plus 0.2 seconds and the
   reply's own delay. An immediate reply ignores that time. Return false
   without changing either optional output if submission fails or no reply is chosen. An immediate reply
   succeeds with a record index of NONE. */
bool __stdcall vocalization_schedule_reply(
	long speaker_index, long listener_index, long record_index, s_vocalization_selection *selection_out,
	long *reply_record_index_out);

#endif
