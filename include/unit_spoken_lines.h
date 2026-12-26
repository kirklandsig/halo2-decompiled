/* The lines a unit speaks: which dialogue definition it speaks with, whether a line may start, and
   starting and stopping it. */

#ifndef UNIT_SPOKEN_LINES_H
#define UNIT_SPOKEN_LINES_H

struct s_unit_dialogue_request;

/* Returns the tag index of the dialogue definition the unit speaks with, or NONE. */
long __fastcall unit_dialogue_get_definition(long unit_index);

/* Returns the name of the unit's dialogue definition, or 0 when it has none. */
long __fastcall unit_dialogue_get_name(long unit_index);

// Returns false for a missing sound or one on cooldown. A nonzero output slot
// receives the sound index even on cooldown, or NONE for a missing sound.
bool __fastcall unit_dialogue_find_sound(long unit_index, short entry_index, long *sound_tag_index);

/* Gives the unit the dialogue definition of the model variant with the given name, or else the model's
   default. If the model has no default either, the first variant with a dialogue definition stands in. */
void __fastcall unit_dialogue_choose_definition(long unit_index, long variant_name);

/* A supplied sound bypasses lookup. */
bool __fastcall unit_dialogue_can_start(
	long unit_index, short entry_index, short priority, long *previous, long *sound_tag_index);

/* Marks the unit silent and tells the vocalization queue about the interruption if the line has a record. */
void __fastcall unit_dialogue_stop(long unit_index);

// The next update starts playback. Only death cries can start on a dead unit.
void __fastcall unit_dialogue_start(long unit_index, s_unit_dialogue_request const *request);

#endif
