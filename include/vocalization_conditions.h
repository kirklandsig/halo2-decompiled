/* The conditions that the rules for spoken lines put on the speaker, the target and other objects, and the
   lookup of the lines that units say by themselves. */

#ifndef VOCALIZATION_CONDITIONS_H
#define VOCALIZATION_CONDITIONS_H

#include "base_definitions.h"

/* Maps a unit's fallback cry to a dialogue line. Returns NONE if the table is missing or the index is
   outside it. */
short __fastcall unit_dialogue_get_fallback_entry(short fallback_index);

/* Condition 0 accepts any object and multiplies the weight by 0.8 to favor more specific rules.
   With no object only condition 0 passes and the weight stays unchanged. */
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight);

#endif
