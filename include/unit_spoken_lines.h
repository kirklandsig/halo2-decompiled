/* A unit's model supplies its voice. Line priority determines who can interrupt it. */

#ifndef UNIT_SPOKEN_LINES_H
#define UNIT_SPOKEN_LINES_H

struct s_unit_dialogue_request;

/* Returns the tag index of the dialogue definition the unit speaks with, or NONE. */
long __fastcall unit_dialogue_get_definition(long unit_index);

/* Returns the name of the unit's dialogue definition, or 0 when it has none. */
long __fastcall unit_dialogue_get_name(long unit_index);

/* Returns true for an existing sound off cooldown. sound_tag_index is required. Initialize it
   to NONE or any other nonzero value to receive the tag even on cooldown, or NONE if missing.
   An initial zero suppresses the write. */
bool __fastcall unit_dialogue_find_sound(long unit_index, short entry_index, long *sound_tag_index);

/* Gives the unit the dialogue definition of the model variant with the given name, or else the model's
   default. If the model has no default either, the first variant with a dialogue definition stands in. */
void __fastcall unit_dialogue_choose_definition(long unit_index, long variant_name);

/* A higher priority can interrupt. Priorities 13 and 14 win ties. Priority 12 must wait for
   notification at priorities 10 and 11. Only priority 15 can speak after death.
   Both pointers are optional. A sound tag other than NONE skips lookup. Otherwise entry_index
   NONE permits a silent line. Any other entry needs a sound, even one on cooldown.
   Even on refusal, write the sound or NONE and copy
   the value at unknown44 in the dialogue state to previous. */
bool __fastcall unit_dialogue_can_start(
	long unit_index, short entry_index, short priority, long *previous, long *sound_tag_index);

/* Marks the unit silent and tells the vocalization queue about the interruption if the line has a record. */
void __fastcall unit_dialogue_stop(long unit_index);

/* Replace the current line without comparing priorities and queue playback for the next update.
   Check unit_dialogue_can_start first for interruption rules. Dead units accept only priority 15. */
void __fastcall unit_dialogue_start(long unit_index, s_unit_dialogue_request const *request);

#endif
