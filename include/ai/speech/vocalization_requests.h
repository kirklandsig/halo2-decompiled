/* Arranges the reply to a spoken line. The line can prompt a direct answer or trigger another dialogue event for
   its listener. vocalization_request, which chooses a line for an event, is declared in ai_dialogue_requests.h. */

#ifndef VOCALIZATION_REQUESTS_H
#define VOCALIZATION_REQUESTS_H

struct s_vocalization_selection;

/* Chooses a reply to the queued line record_index and returns true if the unit or the queue accepts it.
   speaker_index is the unit that says the line being answered. listener_index is its subject or NONE.
   The search starts with the spoken line's type,
   goes on to its parent types (less specific lines) and draws from the first type that has candidates.
   A queued reply asks to start 0.2 seconds after the scheduled end of the spoken line, including its pause,
   plus the reply's own delay. An immediate reply ignores that time.
   On success the optional outputs receive the chosen reply and its record index, which is NONE for an
   immediate reply. Returns false without changing either output if no reply is chosen or submission fails. */
bool __stdcall vocalization_schedule_reply(
	long speaker_index, long listener_index, long record_index, s_vocalization_selection *selection_out,
	long *reply_record_index_out);

#endif
