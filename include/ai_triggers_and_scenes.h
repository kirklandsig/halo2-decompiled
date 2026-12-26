/* The scenario's ai triggers and scenes. */

#ifndef AI_TRIGGERS_AND_SCENES_H
#define AI_TRIGGERS_AND_SCENES_H

/* Starts the script of an order, if it has one, for the squad or squad group of the ai index. */
void __fastcall ai_order_start_script(short order_index, long ai_index);

// The last matching transition sets the order, delay and dialogue. No match leaves the outputs alone.
short __fastcall ai_order_choose_transition(
	short order_index, long squad_index, long squad_group_index, short *delay_ticks_out, short *dialogue_type_out);

/* Finds a trigger by its name, in upper or lower case. Returns -1 if there is none. */
short __fastcall ai_trigger_find_by_name(char const *name);

// A latched trigger stays true once its conditions have been met.
bool __fastcall ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

/* Starts the named scene with the highest scoring of up to 12 casts from three AI indices. */
bool __fastcall ai_scene_try_start(
	long name, short command_script_index, long first_ai_index, long second_ai_index, long third_ai_index);

#endif
