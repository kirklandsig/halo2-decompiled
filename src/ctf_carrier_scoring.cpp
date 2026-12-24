// @flags /O2 /arch:SSE /Gr
/* What happens in each tick to a player who has a flag or bomb in hand: arming the bomb in the arming zone,
   and scoring with the flag or planting the bomb at a goal. */

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "marker_search.h"
#include "game_engine_markers.h"
#include "bit_vector.h"
#include "game_engine_events.h"

bool game_engine_is_round_active();
long unit_inventory_weapon_index(long unit_index, short weapon_index);
short weapon_get_special_kind(long object_index);
bool game_is_distributed_client();
bool game_decides_own_outcomes();
void player_weaken_camouflage(long player_index);
bool assault_is_in_arming_zone(long team, long unit_index);
void __stdcall game_engine_globals_mark_changed(dword mask);
struct s_ctf_goal_query { point3f const *field_0; };
long ctf_find_nearby_goal(s_ctf_goal_query point, long team);
struct s_team_entry;
s_team_entry *game_engine_find_team_entry(short team);
void assault_plant_bomb(long marker_index, long object_index, long player_index);
void game_results_record_flag_score(long player_index, long value14, long value10);
void ctf_award_objective_point(long player_index, long team);
void ctf_return_objective_home(long object_index, bool flag);
void ctf_warn_action_blocked(long player_index, bool flag);

#define MIN(a, b) (((a) > (b)) ? (b) : (a))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))

static inline bool ctf_flag_is_home(s_slot_table *table, long team)
{
	return !(table->flags[team] & 1);
}

/* Updates a player each tick, except on a client. It does nothing unless the unit has the item in its hand.
   The player loses active camouflage if the rules do not give it to the carrier. In Assault (engine 9) a bomb
   has to be armed first: it charges while the carrier is in the arming zone and loses three ticks of charge
   for each tick outside. A flag scores only while the team's own flag is at home, if bit 3 of the engine
   flags asks for that and the game is not played with a single or a neutral flag; otherwise the player gets a
   warning. The copy of the object pool pointer and the one value for the permission match the original's
   code. */
// @retail 0x2403b0
void c_game_engine_markers::v37(long player_index)
{
	s_event event;
	point3f position;
	s_record_pool *objects = g_object_headers;
	if (g_current_game_options->mode == 4 || !game_engine_is_round_active())
		return;
	byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
	long unit_index = *(long *)(player + 0x2c);
	if (unit_index == NONE)
		return;
	byte *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
	long weapon_index = unit_inventory_weapon_index(unit_index, *(signed char *)(unit + 0x212));
	if (*(short *)(unit + 0x1fc) != NONE || weapon_index == NONE || (short)weapon_index == NONE ||
		weapon_get_special_kind(weapon_index) != 1 || *((byte *)g_current_game_options + 0x1128))
		return;
	byte *weapon = *(byte **)(objects->data + (weapon_index & 0xffff) * 12 + 8);
	long slot = *(short *)(weapon + 0x17e);
	if (slot == NONE)
		return;
	if (!g_game_engine_table[g_multiplayer_match_state->engine_index]->p35(player_index, 1) && !game_is_distributed_client())
		player_weaken_camouflage(player_index);
	if (g_current_game_options->engine_index == 9 && !(g_ctf_objective_table->flags[slot] & 8))
	{
		signed char team = *(signed char *)(player + 0xc0);
		if (team == NONE)
			return;
		if (assault_is_in_arming_zone(team, *(long *)(player + 0x2c)))
		{
			if (g_ctf_objective_table->e[slot] == NONE)
			{
				game_engine_event_initialize_inline(&event, 10, 14);
				game_engine_event_set_cause_player(player_index, &event);
				game_engine_event_send(&event);
			}
			long limit = (short)*(short *)((byte *)g_current_game_options + 0x244) * g_game_time_globals->ticks_per_second;
			long ticks = MIN(g_ctf_objective_table->e[slot] + 1, limit);
			g_ctf_objective_table->e[slot] = (short)ticks;
			if ((short)ticks == limit)
			{
				byte_flags_set(&g_ctf_objective_table->flags[slot], 3, true);
				byte_flags_set(&g_ctf_objective_table->flags[slot], 0, true);
				game_engine_event_initialize_inline(&event, 10, 15);
				game_engine_event_set_cause_player(player_index, &event);
				game_engine_event_send(&event);
				game_engine_globals_mark_changed(0x200);
			}
		}
		else
			g_ctf_objective_table->e[slot] = (short)MAX(g_ctf_objective_table->e[slot] - 3, NONE);
		game_engine_globals_mark_changed(0x100);
		return;
	}
	object_get_world_position(*(long *)(player + 0x2c), &position);
	s_ctf_goal_query point = { &position };
	long marker = ctf_find_nearby_goal(point, *(signed char *)(player + 0xc0));
	if (marker == NONE)
		return;
	bool allowed = true;
	if ((g_current_game_options->engine_flags & 8) && *(long *)((byte *)g_current_game_options + 0x240) != 1 && *(long *)((byte *)g_current_game_options + 0x240) != 2 && g_current_game_options->engine_index != 9)
	{
		signed char team = *(signed char *)(player + 0xc0);
		allowed = game_engine_find_team_entry(team) ? ctf_flag_is_home(g_ctf_objective_table, team) : false;
	}
	if (allowed)
	{
		if (game_decides_own_outcomes())
		{
			if (g_current_game_options->engine_index == 9)
				assault_plant_bomb(marker, weapon_index, player_index);
			else
			{
				long team = (short)slot == 8 ? NONE : (short)slot;
				game_results_record_flag_score(player_index, 1, slot);
				ctf_award_objective_point(player_index, (short)team);
				ctf_return_objective_home(weapon_index, false);
			}
		}
	}
	else
		ctf_warn_action_blocked(player_index, true);
}
