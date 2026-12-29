/* Dialogue rules test the source and target of an event before choosing a speaker.
   Units also look up fallback lines here, such as cries of pain or death. */

#ifndef VOCALIZATION_CONDITIONS_H
#define VOCALIZATION_CONDITIONS_H

#include "base_definitions.h"

/* Maps the number of a fallback request to a dialogue line. Such a request needs no event and no rules.
   Its numbers include the _cry_ names in unit_animation_control.cpp and k_melee_fallback_line in
   actor_behavior_melee.cpp. Returns NONE if the table is missing or the index is outside it. */
short __fastcall unit_dialogue_get_fallback_entry(short fallback_index);

/* Returns true if the object meets the dialogue rule's condition from e_vocalization_object_condition
   in vocalization_conditions.cpp. Condition 0 accepts any supplied object and multiplies *weight by 0.8
   if weight is supplied. With object_index NONE only condition 0 passes and the weight stays unchanged. */
bool __stdcall vocalization_is_object_match(short condition, long object_index, real *weight);

#endif
