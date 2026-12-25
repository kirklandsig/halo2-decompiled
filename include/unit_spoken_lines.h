/* The lines a unit speaks: which dialogue definition it speaks with, whether a line may start, and
   starting and stopping it. */

#ifndef UNIT_SPOKEN_LINES_H
#define UNIT_SPOKEN_LINES_H

/* Returns the tag index of the dialogue definition the unit speaks with, or NONE. */
long __fastcall unit_dialogue_get_definition(long unit_index);

/* Returns the name of the unit's dialogue definition, or 0 when it has none. */
long __fastcall unit_dialogue_get_name(long unit_index);

/* Gets the sound that the unit's dialogue has for an entry and tells whether it can be used now, which it
   cannot while it is on cooldown. *tag_index receives the sound or NONE, but only if it is not 0 before
   the call. */
bool __fastcall unit_dialogue_find_sound(long unit_index, short entry_index, long *tag_index);

/* Gives the unit the dialogue definition of the model variant with the given name, or else the model's
   default. If the model has no default either, the first variant with a dialogue definition stands in. */
void __fastcall unit_dialogue_choose_definition(long unit_index, long name);

/* A supplied sound bypasses lookup. */
bool __fastcall unit_dialogue_can_start(
	long unit_index, short entry_index, short priority, long *previous, long *tag_index);

/* Marks the unit silent and tells the vocalization queue about the interruption if the line has a record. */
void __fastcall unit_dialogue_stop(long unit_index);

/* Ends the line the unit is saying and starts the requested one (0x30 bytes that begin with the priority).
   A dead unit starts only lines of priority 15. The sound itself begins in
   unit_dialogue_spoken_line_advance. */
void __fastcall unit_dialogue_start(long unit_index, void const *request);

#endif
