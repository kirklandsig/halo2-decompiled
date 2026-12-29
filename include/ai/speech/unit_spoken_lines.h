/* Gives a unit its voice and starts and stops its lines. The model's dialogue definition
   lists sounds by kind of line. An entry is one kind of line. Some entries are silent.
   unit_dialogue_can_start checks interruptions. unit_dialogue_start skips that check.
   unit_dialogue_state.h describes a line, s_unit_dialogue_request, and names the priorities that have
   a rule of their own. */

#ifndef UNIT_SPOKEN_LINES_H
#define UNIT_SPOKEN_LINES_H

struct s_unit_dialogue_request;

/* Returns the tag index of the dialogue definition the unit speaks with, or NONE. */
long __fastcall unit_dialogue_get_definition(long unit_index);

/* Returns the name of the unit's dialogue definition, or 0 when it has none. */
long __fastcall unit_dialogue_get_name(long unit_index);

/* Returns true if the entry has a sound that is not on cooldown, a timer that keeps some sounds from
   repeating too soon. A sound without the timer is always ready. unit_dialogue_can_start also accepts
   a sound still on cooldown. sound_tag_index must point to a long. Initialize it to NONE or any
   nonzero value to receive the sound index even on cooldown, or NONE if missing. Zero suppresses the write. */
bool __fastcall unit_dialogue_find_sound(long unit_index, short entry_index, long *sound_tag_index);

/* Gives the unit its dialogue definition: that of the first variant with the given name that has one, else the
   model's default, else that of the first variant that has one. If none has one, the unit's definition is NONE.
   Only a variant's definition also updates the stored definition name.
   The playback label, which selects settings for how the sounds play, starts as the model's. A chosen variant
   replaces it unless its own label is zero or NONE. A matching variant without a label can therefore keep
   the label of an earlier variant that had stood in for the missing default. */
void __fastcall unit_dialogue_choose_definition(long unit_index, long variant_name);

/* Returns true if the line passes the sound, death and interruption checks.
   A unit whose current priority is zero is free and accepts any priority, but only a line with a positive
   priority plays. Against a current line the higher priority wins, and 13 and 14 also win ties.
   Priority 12 can interrupt 10 or 11 only after the unit marks listeners as notified for that line.
   Only 15 can start after death. A supplied sound tag other than NONE skips lookup.
   Otherwise entry_index NONE allows silence. Other entries need a sound, even on cooldown.
   Both pointers are optional. Even on refusal sound_tag_index receives the sound tag or NONE, and
   unused_output receives the field of that name in s_unit_dialogue_state, which is always NONE.
   Both callers pass NULL for it. */
bool __fastcall unit_dialogue_can_start(
	long unit_index, short entry_index, short priority, long *unused_output, long *sound_tag_index);

/* Marks the unit silent without stopping the sound. If the request holds a record index other than NONE,
   it marks that record for release and frees marked records in the unit's current side's queue.
   Releasing the record clears the request's index if it still points to that record. */
void __fastcall unit_dialogue_stop(long unit_index);

/* Replaces the current line without comparing priorities. Check unit_dialogue_can_start first.
   Dead units accept only priority 15. The next update tries once to play a pending sound with
   positive priority. unit_dialogue_adopt_sound takes over a sound that already plays and marks it as started. */
void __fastcall unit_dialogue_start(long unit_index, s_unit_dialogue_request const *request);

#endif
