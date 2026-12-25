/* What a spoken line does to those who hear it: its message goes out to the actors near the speaker, a
   reply is looked for, and the unit that the line is meant for looks at the speaker. */

#ifndef VOCALIZATION_LISTENERS_H
#define VOCALIZATION_LISTENERS_H

/* While AI is active, looks for a reply if the line has a record and sends its message to listeners. A
   line cut off or dropped can still send a message with both line_type and record_index set to NONE. */
void __stdcall vocalization_notify_listeners(
	short line_type, long record_index, long speaker_index, void *context_data);

#endif
