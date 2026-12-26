/* Scenario triggers govern squad orders and decide when actors can start a scripted scene. */

#ifndef AI_TRIGGERS_AND_SCENES_H
#define AI_TRIGGERS_AND_SCENES_H

/* Start the order's script, if any, with the squad or squad group in ai_index as its context. */
void __fastcall ai_order_start_script(short order_index, long ai_index);

/* Return the last matching order and optionally its delay and dialogue (NONE for silence).
   With no match, return NONE and leave both outputs untouched. */
short __fastcall ai_order_choose_transition(
	short order_index, long squad_index, long squad_group_index, short *delay_ticks_out, short *dialogue_type_out);

/* Find the first trigger by name, ignoring case. Return NONE if absent or no scenario is loaded. */
short __fastcall ai_trigger_find_by_name(char const *name);

/* Test any or all conditions as the trigger specifies. Pass NONE for an unused squad or group.
   A latched trigger stays true once it fires. */
bool __fastcall ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

/* Test the first trigger group using the first AI argument. Try up to 12 casts from the three
   arguments and use the highest positive score. Return true only if the joint script starts.
   Changes to the actors' voices survive a failed start. */
bool __fastcall ai_scene_try_start(
	long name, short command_script_index, long first_ai_index, long second_ai_index, long third_ai_index);

#endif
