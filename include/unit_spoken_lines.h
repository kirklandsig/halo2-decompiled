/* Gives a unit its voice and starts and stops the lines it speaks. The model supplies the voice as a dialogue
   definition, a tag with a sound for each kind of line. A line's priority decides what may interrupt it. */

#ifndef UNIT_SPOKEN_LINES_H
#define UNIT_SPOKEN_LINES_H

struct s_unit_dialogue_request;

/* Returns the tag index of the dialogue definition the unit speaks with, or NONE. */
long __fastcall unit_dialogue_get_definition(long unit_index);

/* Returns the name of the unit's dialogue definition, or 0 when it has none. */
long __fastcall unit_dialogue_get_name(long unit_index);

/* Returns true if the unit's dialogue entry has a sound and its cooldown has expired.
   The cooldown is the time before the sound may play again. sound_tag_index must point to a long.
   Initialize *sound_tag_index to NONE or any other nonzero value to receive the sound tag index
   even on cooldown, or NONE if missing. An initial zero suppresses the write. */
bool __fastcall unit_dialogue_find_sound(long unit_index, short entry_index, long *sound_tag_index);

/* Gives the unit the dialogue definition of the model variant with the given name, or else the model's
   default. If the model has no default either, the first variant with a dialogue definition stands in. */
void __fastcall unit_dialogue_choose_definition(long unit_index, long variant_name);

/* Return true if the unit can start the requested line and interrupt any current line.
   A higher priority can interrupt. Priorities 13 and 14 win ties. Priority 12 can interrupt
   a line of priority 10 or 11 only after the game marks its listeners as notified.
   Only priority 15 can speak after death.
   Both pointers are optional. A sound tag other than NONE skips lookup. Otherwise entry_index
   NONE permits a silent line. Any other entry needs a sound, even one on cooldown.
   Even on refusal, sound_tag_index receives the sound or NONE and previous_output receives
   the unit's stored previous_output, if the pointers are supplied. The stored value starts
   at NONE. Both callers pass NULL for previous_output. */
bool __fastcall unit_dialogue_can_start(
	long unit_index, short entry_index, short priority, long *previous_output, long *sound_tag_index);

/* Marks the unit silent without stopping the sound.
   If the line waited in the vocalization queue it has a record there, and the queue learns of the interruption. */
void __fastcall unit_dialogue_stop(long unit_index);

/* Replaces the current line without comparing priorities. The next update starts any pending sound.
   A unit can also adopt a sound that is already playing.
   Check unit_dialogue_can_start first for interruption rules. Dead units accept only priority 15. */
void __fastcall unit_dialogue_start(long unit_index, s_unit_dialogue_request const *request);

#endif
