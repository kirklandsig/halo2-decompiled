// Tests which behaviors a level's script can start in a character. The script gives a number of the game's own list, and
// some numbers have no behavior, or one that only proposes others. The game goes on with the script's next order then.

#include "../../../src/ai/squads/command_scripts.cpp"
#include "record_pool_test.h"

enum { ACTION = _behavior_at_rest, GROUP = _behavior_combat, PROPOSAL = _behavior_smash_obstacle };
/* Slot 13 has no name in actor_behavior.h. NOT_WRITTEN is a number that no behavior has. */
enum { WITHOUT_BEHAVIOR = 13, NOT_WRITTEN = -77 };

s_record_pool *g_command_scripts, *g_actors;
s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

/* Gives a character the script's order and returns the behavior that it starts, or NOT_WRITTEN if the order is over at
   once. An order that goes on without a behavior, or is over with one, gives NOT_WRITTEN + 1, which no check accepts. */
static short starts(short number)
{
	s_command_script_runtime_view *script = (s_command_script_runtime_view *)g_command_scripts->data;
	s_cs_state state;
	short behavior = NOT_WRITTEN;

	memset(&state, 0, sizeof(state));
	script->type = _script_order_run_behavior;
	script->command.selector = number;
	g_command_script_behavior_result = &behavior;
	told = 0;
	short result = command_script_update_order(0, 0, &state, 0);
	return (result == _script_order_ongoing) == (behavior != NOT_WRITTEN) ? behavior : (short)(NOT_WRITTEN + 1);
}

/* Returns true if the order ends without starting a behavior and the game logs one message. */
static bool is_passed_over(short number)
{
	return starts(number) == NOT_WRITTEN && told == 1;
}

static void port_test(void)
{
	static s_slot_handler action, group, proposal;

	g_actors = pool_of(memory_before_a_wall(sizeof(s_actor_view)));
	g_command_scripts = pool_of(memory_before_a_wall(sizeof(s_command_script_runtime_view)));
	action.kind = _slot_action;
	group.kind = _slot_group;
	proposal.kind = _slot_trigger;
	g_actor_behavior_handler_table[ACTION] = &action;
	g_actor_behavior_handler_table[GROUP] = &group;
	g_actor_behavior_handler_table[PROPOSAL] = &proposal;

	limit_check(starts(ACTION) == ACTION && starts(GROUP) == GROUP, "a script starts an action and a group");
	limit_check(starts(NONE) == NONE, "it can also name none");
	limit_check(told == 0, "nothing is said");
	limit_check(is_passed_over(WITHOUT_BEHAVIOR), "a number without a behavior is passed over, and the game says so");
	limit_check(is_passed_over(PROPOSAL), "so is one that only proposes others");
	limit_check(is_passed_over(k_slot_type_count) && is_passed_over(30000), "and one past the end of the list");
	limit_check(is_passed_over(-2) && is_passed_over(-30000), "and one below zero");
}
