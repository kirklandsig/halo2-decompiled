/* Makes the record of a line that a unit is to say and puts it in the queue of the unit's side. */

#ifndef VOCALIZATION_RECORD_CREATION_H
#define VOCALIZATION_RECORD_CREATION_H

struct s_vocalization_context;

/* Chooses a sound permutation and returns the queued record index or NONE. The requested start includes
   the line's delay. A reply to the other side may start up to a quarter of a second after that time. */
long __fastcall vocalization_create_queued_record(
	short type, long sound_tag_index, long speaker_index, long start_time, long parent_index,
	s_vocalization_context const *context);

#endif
