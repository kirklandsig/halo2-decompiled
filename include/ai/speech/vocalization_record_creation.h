/* Makes the record of a line that a unit is to say and puts it in the queue of the unit's side. */

#ifndef VOCALIZATION_RECORD_CREATION_H
#define VOCALIZATION_RECORD_CREATION_H

struct s_vocalization_context;

/* Creates a vocalization record for line type, chooses a recording of sound_tag_index, and puts it in
   the queue for the speaker's side. Returns the record index or NONE on failure.
   The requested start is start_time (a game tick) plus the line's start delay. parent_index names the
   record of the line being answered or is NONE for an independent line. The line's definition limits
   how long the queue may delay it. For a reply across sides the limit is a quarter second.
   Using up the sound's recordings requests a cooldown. Rejecting the line does not undo it. */
long __fastcall vocalization_create_queued_record(
	short type, long sound_tag_index, long speaker_index, long start_time, long parent_index,
	s_vocalization_context const *context);

#endif
