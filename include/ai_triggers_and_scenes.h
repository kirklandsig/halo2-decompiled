/* The scenario's ai triggers and scenes. */

#ifndef AI_TRIGGERS_AND_SCENES_H
#define AI_TRIGGERS_AND_SCENES_H

/* Starts the script of an order, if it has one, for the squad or squad group of the ai index. */
void __fastcall ai_order_start_script(short order_index, long ai_index);

/* The last matching transition supplies the order and delay in ticks. Its dialogue value becomes NONE for
   zero or the value plus 0x6e otherwise. With no match the function returns NONE and leaves both
   outputs untouched. */
short __fastcall ai_order_choose_transition(
	short order_index, long squad_index, long squad_group_index, short *delay_ticks_out, short *dialogue_type_out);

/* Finds a trigger by its name, in upper or lower case. Returns -1 if there is none. */
short __fastcall ai_trigger_find_by_name(char const *name);

/* Tests whether a trigger holds for a squad or a group: any of its conditions with combine_mode 0, else
   all. A trigger with flag 1 that has held once holds from then on. */
bool __fastcall ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

/* Starts the named scene with the highest scoring of up to 12 casts from three AI indices. */
bool __fastcall ai_scene_try_start(
	long name, short command_script_index, long ai_index, long ai_index2, long ai_index3);

#endif
