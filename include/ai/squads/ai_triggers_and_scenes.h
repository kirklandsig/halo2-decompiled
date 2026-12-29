/* Scenario triggers govern squad orders and decide when actors can start a scripted scene. */

#ifndef AI_TRIGGERS_AND_SCENES_H
#define AI_TRIGGERS_AND_SCENES_H

/* Start the order's script, if any, with the squad or squad group in ai_index as its context.
   For a group, the caller sets k_squad_group_reference_flag in ai_index. */
void __fastcall ai_order_start_script(short order_index, long ai_index);

/* Each transition in an order lists trigger tests and a next order.
   Return the next order of the last transition whose tests pass for the squad or squad group.
   Optionally return its delay in ticks and dialogue type (NONE for silence).
   With no match, return NONE and leave both outputs untouched. */
short __fastcall ai_order_choose_transition(
	short order_index, long squad_index, long squad_group_index, short *delay_ticks_out, short *dialogue_type_out);

/* Find the first trigger matching up to 32 characters of name, ignoring case.
   Return NONE if absent or no scenario is loaded. */
short __fastcall ai_trigger_find_by_name(char const *name);

/* Test any or all conditions as the trigger specifies. Pass NONE for an unused squad or group.
   Once a latched trigger fires for anyone, it stays true for every squad and group. */
bool __fastcall ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

/* Try to start the named scene and return true only if its joint script starts. A joint script is one
   command script that the actors of the scene share.
   Each AI argument names a squad, squad group, actor or starting location, as ai_script_commands.h explains.
   Pass NONE for an unused argument. The scene cannot start if one of its roles draws from it.
   Skip a scene that has already started unless it is repeatable. Test only the first entry in the scene's
   list of triggers, if present, using the first AI argument. Each role draws actors from one of the three arguments.
   Try up to 12 complete casts and take the first with the highest positive score.
   Changes to dialogue definitions survive a failed start. */
bool __fastcall ai_scene_try_start(
	long name, short command_script_index, long first_ai_index, long second_ai_index, long third_ai_index);

#endif
