// Tests that a character's behaviors stay on their four levels. A group chooses an action or another group, which goes one
// level deeper, and scripts start groups too. A group on the fourth level would have no place for its action, so the game
// leaves it out and takes the next choice.
// @with src/ai/behaviors/actor_behavior.cpp

#include "../../../src/ai/behaviors/actor_behavior_choice.cpp"
#include "record_pool_test.h"

enum { LEVELS = k_actor_behavior_depth };

s_record_pool *g_actors;
s_tag_instance *g_tag_instances;
s_game_time_globals *g_game_time_globals;
short g_actor_behavior_result_none = NONE, g_actor_behavior_result_continue = k_actor_result_continue;
long g_actor_behavior_decision_stamp, g_actor_behavior_running_stamp;
dword g_actor_behavior_allowed_types[k_behavior_type_mask_words], g_actor_behavior_state_mask;

void __fastcall actor_behavior_tick_requests(long) {}

static bool has_script;
static s_slot_group_handler top, script, combat, search;
static s_slot_action_handler rest;

static short __stdcall top_choose(long, short, s_slot *) { return has_script ? _behavior_command_script : _behavior_combat; }
static short __stdcall script_choose(long, short, s_slot *) { return _behavior_combat; }
static short __stdcall search_choose(long, short, s_slot *) { return _behavior_at_rest; }

/* Prefers a search and takes a rest if the search cannot be had in this decision. */
static short __stdcall combat_choose(long, short, s_slot *)
{
	return search.head.disabled_decision_stamp == g_actor_behavior_decision_stamp ? _behavior_at_rest : _behavior_target_search;
}

static void make_behavior(s_slot_handler *handler, short type, short kind)
{
	handler->index = type;
	handler->kind = kind;
	handler->mask = NONE;
	handler->wanted_type = NONE;
	g_actor_behavior_handler_table[type] = handler;
}

static void make_group(s_slot_group_handler *group, short type, short (__stdcall *choose)(long, short, s_slot *))
{
	make_behavior(&group->head, type, _slot_group);
	group->choose = (t_slot_choose)choose;
}

/* Lets the character decide. Returns true if these behaviors are on its levels and the memory in front of the first level
   has not changed. The console writes there when no level is left for a behavior. */
static bool decides(short first, short second, short third, short fourth)
{
	s_actor_view *actor = actor_get(0);
	short wanted[LEVELS] = { first, second, third, fourth };
	byte *before = (byte *)&actor->slots[0] - sizeof(s_slot);
	byte kept[sizeof(s_slot)];
	bool result;

	for (long i = 0; i < LEVELS; i++)
	{
		memset(&actor->slots[i], 0, sizeof(s_slot));
		actor->slots[i].type = NONE;
	}
	actor->deepest_slot_index = NONE;
	memcpy(kept, before, sizeof(kept));
	actor_behavior_run_decision_step(0);
	result = !memcmp(kept, before, sizeof(kept));
	for (long i = 0; i < LEVELS; i++)
		result = result && actor->slots[i].type == wanted[i];
	return result;
}

static void port_test(void)
{
	static s_tag_instance character;
	s_actor_view *actor = (s_actor_view *)memory_before_a_wall(sizeof(s_actor_view));

	limit_seconds(5);
	g_actors = pool_of(actor);
	g_tag_instances = &character;
	g_game_time_globals = (s_game_time_globals *)memory_before_a_wall(sizeof(s_game_time_globals));
	character.bytes = memory_before_a_wall(sizeof(s_character_definition));
	((s_character_definition *)character.bytes)->style_tag_index = NONE;
	memset(&g_actor_behavior_default_types, 0xff, sizeof(g_actor_behavior_default_types));
	actor->first_command_script_index = actor->squad_index = actor->vehicle_index = NONE;
	for (long i = 0; i < k_slot_request_count; i++)
		actor->behavior_requests[i].type = NONE;
	make_group(&top, _behavior_top, top_choose);
	make_group(&script, _behavior_command_script, script_choose);
	make_group(&combat, _behavior_combat, combat_choose);
	make_group(&search, _behavior_target_search, search_choose);
	make_behavior(&rest.head, _behavior_at_rest, _slot_action);

	limit_check(decides(_behavior_top, _behavior_combat, _behavior_target_search, _behavior_at_rest),
		"three groups have their action on the fourth level");
	has_script = true;
	limit_check(decides(_behavior_top, _behavior_command_script, _behavior_combat, _behavior_at_rest),
		"a fourth group is left out, and the third takes an action");
}
