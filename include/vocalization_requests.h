/* Requests for spoken lines: choosing a line and a speaker for an event, handing the choice to the queue
   of the speaker's side, and finding a reply to a line that has been spoken. */

#ifndef VOCALIZATION_REQUESTS_H
#define VOCALIZATION_REQUESTS_H

struct s_vocalization_selection;

/* Tries parent line types until a reply fits. */
bool __stdcall vocalization_schedule_reply(
	long speaker_index, long listener_index, long record_index, s_vocalization_selection *selection_out,
	long *reply_record_index_out);

#endif
