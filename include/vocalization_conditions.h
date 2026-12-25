/* The conditions that the rules for spoken lines put on the speaker, the target and other objects, and the
   lookup of the lines that units say by themselves. */

#ifndef VOCALIZATION_CONDITIONS_H
#define VOCALIZATION_CONDITIONS_H

#include "base_definitions.h"

/* Returns the line type for one of the lines that units say by themselves, such as cries of pain or death,
   or NONE if there is none. The dialogue tag that the game globals name holds the table. */
short __fastcall unit_dialogue_get_fallback_entry(short index);

/* Tests an object against a vocalization rule. Condition 0 accepts any object and multiplies its weight by
   0.8 to favor more specific rules. With no object only condition 0 passes and the weight stays
   unchanged. */
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight);

#endif
