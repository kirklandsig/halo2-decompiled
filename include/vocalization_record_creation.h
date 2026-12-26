/* Makes the record of a line that a unit is to say and puts it in the queue of the unit's side. */

#ifndef VOCALIZATION_RECORD_CREATION_H
#define VOCALIZATION_RECORD_CREATION_H

struct s_vocalization_context;

/* Choose a recording and request start_time (a game tick) plus the line's delay. parent_index is NONE
   for an independent line. For a reply across sides the queue replaces the usual allowance for delay
   with a quarter second. Returns the record index or NONE on failure. A sound cooldown can survive
   a rejected line. */
long __fastcall vocalization_create_queued_record(
	short type, long sound_tag_index, long speaker_index, long start_time, long parent_index,
	s_vocalization_context const *context);

#endif
