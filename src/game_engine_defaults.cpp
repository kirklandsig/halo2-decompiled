// @flags /O2 /arch:SSE /Gr
/* What the multiplayer game engines do unless they have a rule of their own (c_game_engine), the points for
   kills (c_kill_scoring_engine) and most rules of the ball game (c_ball_possession_engine), with the
   markers of its balls. */

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include <string.h>
#include <math.h>
#include "base_definitions.h"
#include "globals.h"
#include "marker_search.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "map_marker_lists.h"

#include "view_context_storage.h"

#include "game_engine_defaults.h"
#include "game_engine_shared_rules.h"
#include "game_engine_state_queries.h"
#include "game_engine_standings.h"
#include "player_interaction.h"
#include "game_results_record_and_updates.h"
#include "game_loop.h"
#include "player_queries.h"
#include "game_engine_team_lookup.h"
#include "team_ball_scoring.h"
#include "localized_string_tables.h"
#include "player_hud_markers.h"
#include "player_team_colors.h"
#include "items.h"
#include "simulation_entity_create.h"

/* The part of the match state that all engines share, as it is sent to the other machines. w0 holds the
   teams in play and w2 the team designators that are given out, one bit each; name holds the team of each
   of the nine designators, or NONE. */
struct s_engine_settings
{
	word w0;
	word w2;
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	s_name18 name;
	byte round_state;
	byte is_game_finished;
	word current_round;
	word round_time;
	word unknown22;
};

/* The state of one player, as it is sent to the other machines. The speed multiplier is a real copied as a long. */
struct s_player_update
{
	byte waypoint_action;
	byte unknown01[3];
	long respawn_ticks;
	point3f death_position;
	long speed_multiplier;
	byte is_blocking_teleporter;
	byte unknown19;
	short remaining_life_count;
	long betrayer_slot_index;
	word respawn_seconds;
	byte has_vehicle_entry_ban;
	byte is_active_in_game;
	byte is_sitting_out;
	byte unknown25;
	word connection_statistics[8];
};

struct s_player
{
	short identifier;
	word flags;
	byte unknown04[0x2c - 4];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x164 - 0xc1];
	long respawn_ticks;
	byte unknown168[0x170 - 0x168];
	long respawn_seconds;
	byte unknown174[0x19c - 0x174];
	long speed_scale;
	byte unknown1a0[0x1ac - 0x1a0];
	short lives_remaining;
	byte unknown1ae[2];
	long betrayer_player_index;
	byte unknown1b4[0x21c - 0x1b4];
};

struct s_object
{
	byte unknown00[0x13c];
	long owner;
	byte unknown140[0x17e - 0x140];
	short objective_index;
};

struct s_object_header
{
	byte unknown00[8];
	s_object *object;
};

struct s_stats_state
{
	byte unknown00[0xc];
	long home_marker_indices[1];
};

struct s_game_engine_data
{
	byte unknown00[0x18];
	char next_point_ticks[3];
};

struct s_tag_b
{
	byte unknown00[0x1c];
	long value;
};

struct s_tag_a
{
	byte unknown00[4];
	s_tag_b *b;
};

s_game_engine_data *g_oddball_game_state;
/* The death position that stands for none. */
point3f g_game_engine_invalid_death_position = { 0.0f, 0.0f, 500.0f };

static inline s_current_game *options()
{
	return g_current_game;
}

static inline s_player *player_try_get(long index)
{
	s_player *player = 0;

	if (index != NONE && index >= 0 && index < g_player_records->high_water_index)
	{
		s_player *p = (s_player *)(g_player_records->data + g_player_records->size * index);
		if (p->identifier != 0)
			player = p;
	}
	return player;
}

static inline s_player *player_get(long index)
{
	return (s_player *)(g_player_records->data + (index & 0xffff) * 0x21c);
}


static inline c_game_engine_interface *current_engine_peer()
{
	return g_game_engine_table[g_multiplayer_match_state->engine_index];
}

static inline bool game_engine_teams_are_hostile(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = current_engine_peer();

	if (engine)
	{
		result = engine->teams_are_hostile(team, other_team);
	}
	return result;
}

static inline bool game_is_team_game()
{
	bool result = false;

	if (current_engine_peer())
	{
		result = TEST_FIELD_BIT(options()->variant_flags.bit0);
	}
	return result;
}

// Adds an icon of kind 5 in the given color to a marker, which has room for two. Always returns true.
// @retail 0x2bcf10
bool marker_list_add_point(s_marker_list *list, s_color_bits const *color)
{
	if (list->count < 2)
	{
		list->b0 = 1;
		list->items[list->count].kind = 5;
		list->items[list->count].a = *color;
		list->items[list->count].b = *color;
		list->items[list->count].r = 0.0f;
		list->items[list->count].index = NONE;
		list->count++;
	}
	return true;
}

// Fills in a marker in the given color over an item, or over the unit that carries it. Always returns true.
// @retail 0x2bcf90
bool marker_list_build_for_item(s_marker_list *list, s_color_bits const *color, long item_index)
{
	list->b0 = 1;
	list->b1 = 0;
	list->label_index = 1;
	item_get_carried_position(item_index, &list->position);
	list->base_height = 0.1f;
	list->maximum_lift = 0.1f;
	list->screen_height_offset = 0.0f;
	list->ignored_object_index = item_index;
	list->primary_color = *color;
	list->secondary_color = *color;
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 0;
	marker_list_add_point(list, color);
	return true;
}

// Gives the color of a ball's marker (team is the number of the ball): gray while nobody carries it, the
// team color of the carrier in team games, else one of two fixed colors, by the type of the player who
// looks at it.
// @retail 0x2bc5c0
void ball_marker_color(long ball_index, s_color_bits *color)
{
	s_game_engine_object_entry *entry = (s_game_engine_object_entry *)game_engine_find_objective_entry((short)ball_index);

	if (entry)
	{
		long player_index = entry->carrier_player_index;

		if (player_index == NONE)
		{
			*color = *(s_color_bits *)g_color_rgb_gray;
		}
		else if (game_is_team_game())
		{
			color3f team_color;
			long team_index = player_get(player_index)->team;

			team_color = team_get_color(team_index);
			*color = *(s_color_bits *)&team_color;
		}
		else
		{
			s_color_bits *marker = (s_color_bits *)&g_hud_marker_style_colors[0].red;

			if (g_render_view_storage.view_context.local_user != NONE)
			{
				long local_player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

				if (local_player_index != NONE)
				{
					byte *player = (byte *)(g_player_records->data + (local_player_index & 0xffff) * 0x21c);

					if (player[0x88] == 1 || player[0x88] == 3)
					{
						marker = (s_color_bits *)&g_hud_marker_style_colors[1].red;
					}
				}
			}
			*color = *marker;
		}
	}
	else
	{
		*color = *(s_color_bits *)g_color_rgb_gray;
	}
}

PRIVATE __forceinline real team_ball_offset_squared(point3f const *home, point3f const *position)
{
    vector3f delta;
    vector3d_from_points3d(position, home, &delta);
    real result = delta.k * delta.k;
    result += delta.i * delta.i;
    result += delta.j * delta.j;
    return result;
}

// Tells whether a ball that nobody carries is more than half a world unit away from its home marker.
// @retail 0x2bd020
bool ball_is_away_from_home(long ball_index)
{
	bool result = false;
	s_game_engine_object_entry *entry = (s_game_engine_object_entry *)game_engine_find_objective_entry((short)ball_index);

	if (entry && entry->carrier_unit_index == NONE)
	{
		point3f home;

		if (oddball_get_home_position(&home, ball_index))
		{
			point3f position;

			object_get_world_position(entry->object_index, &position);
			if (team_ball_offset_squared(&home, &position) > 0.25f)
			{
				result = true;
			}
		}
	}
	return result;
}

// The round changes to a new state.
// @retail 0x72c70
void c_game_engine::on_round_state_changed(long)
{
}

/* A callback that does nothing. In the original it is the same code as c_game_engine::on_round_state_changed. */
void __stdcall callback_ignore_argument(dword value)
{
}

// Gives the type of the engine's simulation entity.
// @retail 0x99810
long c_game_engine::get_simulation_entity_type()
{
	return _simulation_entity_slayer_globals;
}

// Gives the number of the game type.
// @retail 0x9a280
long c_game_engine::get_type()
{
	return _match_engine_oddball;
}

// This machine takes over the game.
void c_game_engine::on_authority_transfer()
{
}

// Writes the text for a token in the message of an event and returns its length; the default knows no tokens.
// @retail 0x241510
long c_game_engine::get_event_token_text(long, long, long, long, long)
{
	return 0;
}

// Prepares a round.
// @retail 0x24dc40
bool c_game_engine::prepare_round()
{
	return true;
}

// @retail 0x24dc50
void c_game_engine::add_spawn_influences(long, long)
{
}

// Lets the engine change the ticks that are left in the round.
// @retail 0x24dd40
long c_game_engine::get_round_ticks_remaining(long a, bool, bool)
{
	return a;
}

// @retail 0x24dd60
long c_game_engine::get_objective_top_scorer(long)
{
	return NONE;
}

// Tells whether two teams are enemies.
// @retail 0x24dd70
bool c_game_engine::teams_are_hostile(short a, short b)
{
	return a != b;
}

// Gives the event to announce for a kill; the default has none.
// @retail 0x24dd90
long c_game_engine::get_kill_event(long, long, bool)
{
	return NONE;
}

// Tells whether the rules give a player bonus b: 1 is camouflage, 2 more damage, 3 less damage taken. Here
// the game variant gives them to everyone or to no one.
// @retail 0x24dda0
bool c_game_engine::player_has_bonus(long, long b)
{
	bool result = false;
	if (b == 2)
		result = options()->variant_flags.has_damage_bonus;
	else if (b == 3)
		result = options()->variant_flags.has_damage_resistance;
	else if (b == 1)
		result = options()->variant_flags.grants_combat_trait;
	return result;
}

// Gives the engine's status message for a player; the default has none.
// @retail 0x24de40
long c_game_engine::get_player_status_message(long, byte *b)
{
	*b = 1;
	return NONE;
}

// Sets the sent state of a player to its first values: a speed factor of 1, no last betrayer and all else 0.
// @retail 0x24de50
void c_game_engine::initialize_player_state(long, long, real *out)
{
	memset(out, 0, 0x38);
	out[5] = 1.0f;
	((long *)out)[7] = NONE;
}

// Sets the sent state of the match to its first values: all 0, and no designator given to a team.
// @retail 0x24e320
void c_game_engine::initialize_shared_settings(s_engine_settings *settings)
{
	memset(settings, 0, 0x24);
	memset(&settings->name, 0xff, sizeof(settings->name));
}

// Brings the sent state of the match up to date. mask tells which parts to look at, and the bits of those
// that changed are added to changed: 1 the teams, 2 the state of the round, 4 the end of the game, 8 the
// number of the round, 0x10 the round clock.
// @retail 0x24e360
void c_game_engine::build_shared_settings(byte mask, dword *changed, s_engine_settings *settings)
{
	s_multiplayer_match_state *g = g_multiplayer_match_state;

	if (mask & 1)
	{
		if (settings->w0 != g->teams_in_play || settings->w2 != g->assigned_teams || settings->selectable_teams != g->selectable_teams ||
			settings->playing_teams != g->playing_teams || settings->participating_teams != g->participating_teams ||
			memcmp(&settings->name, &g->name, sizeof(s_name18)) != 0)
		{
			settings->w0 = g->teams_in_play;
			settings->w2 = g->assigned_teams;
			settings->selectable_teams = g->selectable_teams;
			settings->playing_teams = g->playing_teams;
			settings->participating_teams = g->participating_teams;
			settings->name = g->name;
			*changed |= 1;
		}
	}
	if (mask & 2)
	{
		if (settings->round_state != g->round_state)
		{
			settings->round_state = (byte)g->round_state;
			*changed |= 2;
		}
	}
	if (mask & 4)
	{
		if ((bool)settings->is_game_finished != g->has_finished)
		{
			settings->is_game_finished = g->has_finished != 0;
			*changed |= 4;
		}
	}
	if (mask & 8)
	{
		if (settings->current_round != g->current_round_index)
		{
			settings->current_round = g->current_round_index;
			*changed |= 8;
		}
	}
	if (mask & 0x10)
	{
		if (settings->round_time != g->round_time)
		{
			settings->round_time = g->round_time;
			*changed |= 0x10;
		}
	}
}

// Applies the match state received from the host. The mask values are the same as in build_shared_settings. Mask 0x04
// starts the countdown to the end of the game, whatever is_game_finished says.
// @retail 0x24e490
bool c_game_engine::apply_shared_settings(byte mask, s_engine_settings *settings)
{
	if (mask & 1)
	{
		s_multiplayer_match_state *g = g_multiplayer_match_state;
		g->teams_in_play = settings->w0;
		g->assigned_teams = settings->w2;
		g->selectable_teams = settings->selectable_teams;
		g->playing_teams = settings->playing_teams;
		g->participating_teams = settings->participating_teams;
		g->name = settings->name;
		players_reapply_configurations();
		game_results_mark_active_teams();
	}
	s_multiplayer_match_state *g = g_multiplayer_match_state;
	if (mask & 2)
	{
		if (g->round_state != settings->round_state)
		{
			game_engine_on_round_state_changed(settings->round_state);
			g = g_multiplayer_match_state;
			g->round_state = settings->round_state;
		}
	}
	if (mask & 4)
		game_finish_countdown_start();
	if (mask & 8)
		g->current_round_index = settings->current_round;
	if (mask & 0x10)
		g->round_time = settings->round_time;
	return true;
}

// Takes over the parts of a player's state that arrived from the machine in charge: 1 the respawn time and
// the place of death, 2 the speed, 4 the marker, 8 whether the player blocks a teleporter, 0x10 the
// connection statistics, 0x20 the lives left, 0x40 the last betrayer, 0x80 the respawn time to show, 0x100
// the ban from vehicles, 0x200 active in the game, 0x400 sitting out. Returns false if there is no such
// player.
// @retail 0x24e0e0
bool c_game_engine::apply_player_update(short player_index, dword mask, long, s_player_update *update)
{
	long index = player_index;
	s_player *player = player_try_get(index);
	bool result = false;

	if (player)
	{
		if (mask & 1)
		{
			player->respawn_ticks = update->respawn_ticks;
			g_multiplayer_match_state->players[index].death_marker_duration_ticks = (word)update->respawn_ticks;
			g_multiplayer_match_state->players[index].death_marker_remaining_ticks = (word)update->respawn_ticks;
			g_multiplayer_match_state->players[index].death_position = update->death_position;
			if (fabs(g_multiplayer_match_state->players[index].death_position.x - g_game_engine_invalid_death_position.x) < 0.0001f &&
				fabs(g_multiplayer_match_state->players[index].death_position.y - g_game_engine_invalid_death_position.y) < 0.0001f &&
				fabs(g_multiplayer_match_state->players[index].death_position.z - g_game_engine_invalid_death_position.z) < 0.0001f)
				g_multiplayer_match_state->players[index].has_death_marker = 0;
			else
				g_multiplayer_match_state->players[index].has_death_marker = 1;
		}
		if (mask & 2)
			player->speed_scale = update->speed_multiplier;
		if (mask & 4)
			g_multiplayer_match_state->players[index].waypoint_action = update->waypoint_action;
		if (mask & 8)
		{
			if (update->is_blocking_teleporter)
				player->flags |= 0x4;
			else
				player->flags &= ~0x4;
		}
		if (mask & 0x10)
			memcpy(&g_multiplayer_match_state->connection_statistics[index * 4], update->connection_statistics, 16);
		if (mask & 0x20)
			player->lives_remaining = update->remaining_life_count;
		if (mask & 0x40)
		{
			long owner = update->betrayer_slot_index;
			s_player *op = player_try_get(owner);
			long value = NONE;
			if (op)
			{
				value = NONE;
				if (owner != NONE)
					value = (((s_player *)(g_player_records->data + g_player_records->size * owner))->identifier << 16) | owner;
			}
			player->betrayer_player_index = value;
		}
		if (mask & 0x80)
			player->respawn_seconds = update->respawn_seconds;
		if (mask & 0x100)
		{
			if (update->has_vehicle_entry_ban)
				player->flags |= 0x800;
			else
				player->flags &= ~0x800;
		}
		if (mask & 0x200)
		{
			if (update->is_active_in_game)
				player->flags |= 0x1;
			else
				player->flags &= ~0x1;
		}
		if (mask & 0x400)
		{
			if (update->is_sitting_out)
				player->flags |= 0x4000;
			else
				player->flags &= ~0x4000;
		}
		result = true;
	}
	return result;
}

// @retail 0x2bc1a0
bool c_kill_scoring_engine::v4(long a)
{
	bool result = false;

	switch (a)
	{
	case 1:
		result = true;
		break;
	}
	return result;
}

// Outside mode 4, a kill earns a point and a betrayal costs one unless victim flag 0x2 is set.
// In engine_flags, mask 2 penalizes suicide under the same condition and mask 4 penalizes every death.
// Mask 1 adds a point for awards 0 to 14 and one for killing a leader, including ties.
// @retail 0x2bc000
void c_kill_scoring_engine::on_player_kill(long killer, long victim, bool suicide_or_betrayal, long award)
{
	if (options()->simulation_mode != 4)
	{
		if (killer != NONE && !(player_get(victim)->flags & 0x2))
		{
			if (!suicide_or_betrayal)
				game_engine_add_player_score(1, killer);
			else if (victim != killer || (options()->engine_flags & 2))
				game_engine_add_player_score(NONE, killer);
		}
		if (options()->engine_flags & 4)
			game_engine_add_player_score(NONE, victim);
		if (options()->engine_flags & 1)
		{
			long valid = 0;
			if (award != NONE && award >= 0 && award <= 0xe)
				valid = 1;
			if (killer != NONE && killer != victim && !suicide_or_betrayal)
			{
				long team;
				if (game_engine_is_team_game())
					team = player_get(killer)->team;
				else
					team = NONE;
				long r = game_engine_get_player_rank(victim, team, 0);
				if (r / 2 == 0)
					valid++;
			}
			game_engine_add_player_score(valid, killer);
		}
	}
}

// Sets up the ball game for a map: clears its state and finds the home markers of up to three balls.
// @retail 0x2bc2e0
bool c_ball_possession_engine::initialize_for_map()
{
	s_stats *stats = &g_multiplayer_match_state->stats;
	memset(stats, 0, sizeof(s_stats));
	g_oddball_game_state = (s_game_engine_data *)stats;
	long *p = (long *)((byte *)stats + 0xc);
	p[0] = NONE;
	p[1] = NONE;
	p[2] = NONE;
	marker_find_matching(0, 0.0f, 4, 8, NONE, 3, p, 0.0f);
	return true;
}

// Sends the event that opens the ball game (type 4, subtype 0) for a player whose machine became ready.
// @retail 0x2bc370
void c_ball_possession_engine::on_player_ready(long a)
{
	if (options()->simulation_mode != 4)
	{
		s_event e;
		e.type = 4;
		e.subtype = 0;
		e.a = a;
		e.cause_player_index = NONE;
		e.cause_team = NONE;
		e.effect_player_index = NONE;
		e.effect_team = NONE;
		e.f = 0;
		e.g = NONE;
		simulation_event_send_game_engine(&e);
		game_engine_event_dispatch(&e);
	}
}

// Gives the speed factor of a player: 1, and for one who carries a ball 0.75, 1 or 1.25 by the game variant.
// @retail 0x2bc3d0
real c_ball_possession_engine::get_player_speed_multiplier(long a)
{
	real result = 1.0f;

	if (player_find_unit_item_of_type(a, 2) != NONE)
	{
		switch (options()->ball_carrier_speed)
		{
		case 1:
			result = 1.0f;
			break;
		case 2:
			result = 1.25f;
			break;
		default:
			result = 0.75f;
			break;
		}
	}
	return result;
}

// Picking up ball a starts a one-second timer for the first point. If unit b has a player,
// event type 4, subtype 2 announces the pickup.
// @retail 0x2bc420
void c_ball_possession_engine::on_objective_picked_up(long a, long b)
{
	s_record_pool *objects = g_object_headers;
	long index = ((s_object_header *)objects->data)[a & 0xffff].object->objective_index;

	if (index >= 0 && index < 3)
	{
		g_oddball_game_state->next_point_ticks[index] = (char)g_game_time_globals->ticks_per_second;
		if (b != NONE)
		{
			s_object *object = ((s_object_header *)objects->data)[b & 0xffff].object;

			if (object->owner != NONE)
			{
				long owner = object->owner;
				s_event e;

				game_engine_event_initialize_inline(&e, 4, 2);
				e.cause_player_index = owner;
				e.cause_team = event_player_get(owner)->team;
				game_engine_event_send(&e);
			}
		}
	}
}

// If unit b has a player, event type 4, subtype 3 announces the drop. The scoring timer for ball a
// stops even if there is no unit or player.
// @retail 0x2bc4f0
void c_ball_possession_engine::on_objective_dropped(long a, long b)
{
	s_object_header *headers = (s_object_header *)g_object_headers->data;
	long index = headers[a & 0xffff].object->objective_index;

	if (index >= 0 && index < 3)
	{
		if (b != NONE)
		{
			s_object *object = headers[b & 0xffff].object;

			if (object->owner != NONE)
			{
				long owner = object->owner;
				s_event e;

				game_engine_event_initialize_inline(&e, 4, 3);
				e.cause_player_index = owner;
				e.cause_team = event_player_get(owner)->team;
				game_engine_event_send(&e);
			}
		}
		g_oddball_game_state->next_point_ticks[index] = NONE;
	}
}

// Weakens the camouflage of a player who carries a ball, unless the rules give the player camouflage.
// @retail 0x2bc920
void c_ball_possession_engine::update_player(long a)
{
	if (player_get(a)->unit_index != NONE)
	{
		if (player_find_unit_item_of_type(a, 2) != NONE)
		{
			c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
			if (!engine->player_has_bonus(a, 1))
			{
				if (options()->simulation_mode != 4)
					player_weaken_camouflage(a);
			}
		}
	}
}

// Updates each ball of the game in every tick, or makes the ball again if there is none. mode_setting is the
// number of balls. Only the machine in charge does this.
// @retail 0x2bcbb0
void c_ball_possession_engine::update()
{
	if (options()->simulation_mode != 4)
	{
		for (long i = 0; i < options()->mode_setting; i++)
		{
			if (((s_stats_state *)g_oddball_game_state)->home_marker_indices[i] != NONE)
			{
				if (game_engine_find_objective_entry((short)i))
					oddball_update_ball(i);
				else
					oddball_spawn_ball(i);
			}
		}
	}
}

// Writes a fixed text of the game's global string list into the buffer that a points to.
// @retail 0x2bd910
void c_oddball_hill_engine_base::format_score_column_label(long a)
{
	s_tag_header_globals *view = g_globals_tag;

	if (view && view->index != NONE)
	{
		s_tag_a *tag = (s_tag_a *)g_tag_instances[view->index & 0xffff].data;
		long value = tag->b->value;
		if (value != NONE)
			localized_text_copy(value, 0x7000232, (word *)a);
	}
}

/* What player_iterator_next steps through: the current player, then the position in the players. */
struct s_player_iterator_view
{
	s_player *player;
	s_record_pool *array;
	long index;
	long next;
};

// Draws the markers of the balls and, in team games, of the teammates on the HUD of a local player. In marker
// mode 0 a ball has a marker unless a teammate carries it, in mode 1 only while nobody does, and in the other
// modes never. Except in mode 3, the marker of a teammate who carries a ball gets an icon for the ball.
// @retail 0x2bc6e0
void c_ball_possession_engine::draw_player_hud(long local_player)
{
	long player_index = NONE;

	if (local_player != NONE)
	{
		player_index = g_local_player_assignments->entries[local_player];
	}
	s_player *player = player_get(player_index);
	long mode = options()->ball_marker_mode;
	long ball_count = options()->mode_setting;
	s_color_bits color;
	s_marker_list list;

	for (long ball_index = 0; ball_index < ball_count; ball_index++)
	{
		s_game_engine_object_entry *entry = (s_game_engine_object_entry *)game_engine_find_objective_entry((short)ball_index);

		ball_marker_color(ball_index, &color);
		if (entry)
		{
			switch (mode)
			{
			case 0:
				if (entry->carrier_player_index != NONE && !game_engine_teams_are_hostile(player_get(entry->carrier_player_index)->team, player->team))
				{
					continue;
				}
				break;
			case 1:
				if (entry->carrier_player_index != NONE)
				{
					continue;
				}
				break;
			default:
				continue;
			}
			if (marker_list_build_for_item(&list, &color, entry->object_index))
			{
				hud_marker_draw_list(&list);
			}
		}
	}
	if (player_index != NONE && game_is_team_game() && player->unit_index != NONE)
	{
		s_player_iterator_view iterator;

		iterator.array = g_player_records;
		iterator.next = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long other = iterator.index;

			if (other != player_index)
			{
				if (!game_engine_teams_are_hostile(iterator.player->team, player->team))
				{
					if (player_marker_build(other, &list))
					{
						long unit = player_find_unit_item_of_type(other, 2);

						if (unit != NONE && mode != 3)
						{
							long ball_index = ((s_object_header *)g_object_headers->data)[unit & 0xffff].object->objective_index;

							ball_marker_color(ball_index, &color);
							marker_list_add_point(&list, &color);
						}
						hud_marker_draw_list(&list);
					}
				}
			}
		}
	}
}
