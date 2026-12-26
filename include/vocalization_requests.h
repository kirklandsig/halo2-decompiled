/* A spoken line can prompt a direct answer or trigger another dialogue event for its listener. */

#ifndef VOCALIZATION_REQUESTS_H
#define VOCALIZATION_REQUESTS_H

struct s_vocalization_selection;

/* Chooses a reply to the queued line record_index and submits it. listener_index is the subject of that
   line or NONE. The search starts with the spoken line's type, goes on to its parent types (less specific
   lines) and draws from the first type that has candidates.
   A queued reply asks to start 0.2 seconds after the scheduled end of the spoken line, including its pause,
   plus the reply's own delay. An immediate reply ignores that time and succeeds with a record index of NONE.
   Returns false without changing either optional output if no reply is chosen or submission fails. */
bool __stdcall vocalization_schedule_reply(
	long speaker_index, long listener_index, long record_index, s_vocalization_selection *selection_out,
	long *reply_record_index_out);

#endif
