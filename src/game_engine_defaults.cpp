// @flags /O2 /arch:SSE /Gr
/* Implements the default multiplayer rules and updates to match and player state.
   Start with c_game_engine::build_shared_settings and apply_shared_settings for match updates.
   For Slayer scoring, start with c_kill_scoring_engine::on_player_kill.
   For Oddball, start with c_ball_possession_engine::update. This file handles carriers and markers
   on the heads-up display (HUD). team_ball_scoring.cpp scores possession. */

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include <string.h>
#include <math.h>
#include "base_definitions.h"
#include "player_update_fields.h"
#include "globals.h"
#include "marker_search.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "hud_marker.h"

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

#include "game_engine_globals_update.h"
#include "game_variant_validation.h"
#include "unit_record.h"
#include "weapons.h"
#include "teleporters.h"
#include "first_person_users.h"
#include "layout_checks.h"

enum
{
	k_player_blocking_teleporter_flag = 1 << _teleporter_player_blocking_teleporter_bit
};

enum
{
	// Bits of engine_flags in a Slayer variant.
	k_slayer_bonus_points_flag = 1,
	k_slayer_suicide_penalty_flag = 2,
	k_slayer_death_penalty_flag = 4,

	k_slayer_point_penalty = -1,
	k_last_bonus_award = 0xe // _kill_award_headshot in game_engine_shared_rules.cpp
};

// Which balls get a marker on the HUD (s_current_game::ball_marker_mode).
// In every mode but the last, a ball icon joins the marker of a teammate who carries a ball.
enum e_ball_marker_mode
{
	_ball_marker_loose_or_enemy = 0,
	_ball_marker_loose_only = 1,
	_ball_marker_teammates_only = 2,
	_ball_marker_hidden = 3
};

enum
{
	// The scenario markers where a ball starts, and the base number they must have.
	_scenario_marker_oddball_spawn = 4,
	k_oddball_home_team_designator = 8,

	// Subtypes of _game_event_group_oddball.
	_oddball_event_player_ready = 0,
	_oddball_event_picked_up = 2,
	_oddball_event_dropped = 3,

	// Values of ball_carrier_speed. Anything else, normally 0, is slow.
	_carrier_speed_normal = 1,
	_carrier_speed_fast = 2,

	k_ball_marker_icon = 5, // s_marker_icon::kind
	_oddball_hill_score_column_label = 0x7000232 // a string handle (string_handles.h)
};

#define k_invalid_death_height 500.0f
#define k_death_position_epsilon 0.0001f
#define k_ball_marker_height 0.1f
#define k_ball_home_radius_squared 0.25f
#define k_carrier_speed_fast_multiplier 1.25f
#define k_carrier_speed_slow_multiplier 0.75f

/* The state of one player in a multiplayer update, as apply_player_update reads it on a client.
   The host fills the same bytes as s_replicated_player_state in build_player_update
   (multiplayer_player_replication.cpp). This view reads the flags as bytes and copies the speed as a long.
   The code that writes and reads the packet uses s_game_engine_player_update (simulation_unit_events.cpp),
   which names the individual statistics. */
struct s_player_update
{
	byte marker_activity;
	byte padding_after_marker_activity[3];
	long death_marker_duration_ticks;
	point3f death_position;
	union
	{
		long speed_scale_bits;
		real speed_scale;
	};
	byte has_teleporter_warning;
	byte padding_after_teleporter_warning;
	short remaining_life_count;
	long betrayer_slot_index;
	word respawn_seconds;
	byte has_vehicle_entry_ban;
	byte connected;
	byte respawn_held;
	byte padding_after_respawn_held;
	word connection_statistics[k_connection_statistics_words];
};

CHECK_SIZE(s_player_update, 0x38);
CHECK_OFFSET(s_player_update, speed_scale, 0x14);
CHECK_OFFSET(s_player_update, betrayer_slot_index, 0x1c);
CHECK_OFFSET(s_player_update, connection_statistics, 0x26);

s_oddball_state *g_oddball_game_state;
/* The death position that stands for none. */
point3f g_game_engine_invalid_death_position = { 0.0f, 0.0f, k_invalid_death_height };

// Returns the settings in force for this match.
static inline s_current_game *options()
{
	return g_current_game;
}

// Returns the current occupant of a player slot, or null for an empty or invalid slot.
static inline s_player_datum *player_try_get(long slot)
{
	s_player_datum *player = 0;

	if (slot != NONE && slot >= 0 && slot < g_player_records->high_water_index)
	{
		s_player_datum *candidate = (s_player_datum *)(g_player_records->data + g_player_records->size * slot);
		if (candidate->identifier != 0)
			player = candidate;
	}
	return player;
}

// Returns true if the active game mode considers the teams hostile. Without an engine it returns false.
// The ball HUD checks hostility inline instead of calling game_engine_is_opposing_team to match the original's code.
static inline bool game_engine_teams_are_hostile(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = game_engine_get();

	if (engine)
	{
		result = engine->teams_are_hostile(team, other_team);
	}
	return result;
}

// Adds a ball icon if there is room and always returns true.
// The icon keeps the edge pointer visible and prevents pointer and border fading.
// HUD opacity and marker alpha still apply.
// @retail 0x2bcf10
bool marker_add_ball_icon(s_hud_marker *hud_marker, s_color_bits const *color)
{
	if (hud_marker->icon_count < k_hud_marker_icon_capacity)
	{
		hud_marker->never_fades = true;
		hud_marker->icons[hud_marker->icon_count].kind = k_ball_marker_icon;
		hud_marker->icons[hud_marker->icon_count].primary_color = *color;
		hud_marker->icons[hud_marker->icon_count].secondary_color = *color;
		hud_marker->icons[hud_marker->icon_count].timer_fraction = 0.0f;
		hud_marker->icons[hud_marker->icon_count].player_index = NONE;
		hud_marker->icon_count++;
	}
	return true;
}

// Builds a marker in the given color over an item or its carrier and always returns true.
// @retail 0x2bcf90
bool marker_build_for_item(s_hud_marker *hud_marker, s_color_bits const *color, long item_index)
{
	hud_marker->never_fades = true;
	hud_marker->has_border = false;
	hud_marker->label_index = k_hud_marker_label_index;
	item_get_position_or_carrier_head(item_index, &hud_marker->position);
	hud_marker->base_height = k_ball_marker_height;
	hud_marker->maximum_lift = k_marker_default_maximum_lift;
	hud_marker->screen_height_offset = 0.0f;
	hud_marker->ignored_object_index = item_index;
	hud_marker->primary_color = *color;
	hud_marker->secondary_color = *color;
	hud_marker->alpha = 1.0f;
	hud_marker->fill_fraction = 1.0f;
	hud_marker->icon_count = 0;
	marker_add_ball_icon(hud_marker, color);
	return true;
}

// Gives the ball's HUD marker color. Without a player carrier it is gray.
// Otherwise it uses the carrier's team color in team games and the viewer's HUD style
// in individual games, with the default style for an unassigned view.
// @retail 0x2bc5c0
void ball_marker_color(long ball_index, s_color_bits *color)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

	if (entry)
	{
		long player_index = entry->carrier_player_index;

		if (player_index == NONE)
		{
			color->rgb = *g_color_rgb_gray;
		}
		else if (game_engine_is_team_variant())
		{
			color3f team_color;
			long team_index = PLAYER_DATUM_AT(player_index)->team;

			team_color = team_get_color(team_index);
			color->rgb = team_color;
		}
		else
		{
			color3f *marker = &g_hud_marker_style_colors[_hud_marker_style_default].rgb;

			if (g_render_view_storage.view_context.local_user != NONE)
			{
				long viewer_player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];

				if (viewer_player_index != NONE)
				{
					// Keep the viewer lookup here to match the original's code.
					s_player_datum *viewer = PLAYER_DATUM_AT(viewer_player_index);

					if (viewer->settings.representation_byte == _campaign_representation_alternate_hud ||
						viewer->settings.representation_byte == _multiplayer_representation_alternate_hud)
					{
						marker = &g_hud_marker_style_colors[_hud_marker_style_alternate].rgb;
					}
				}
			}
			color->rgb = *marker;
		}
	}
	else
	{
		color->rgb = *g_color_rgb_gray;
	}
}

// Returns the squared distance from the ball to its home marker.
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
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

	if (entry && entry->carrier_unit_index == NONE)
	{
		point3f home;

		if (oddball_get_home_position(&home, ball_index))
		{
			point3f position;

			object_get_world_position(entry->object_index, &position);
			if (team_ball_offset_squared(&home, &position) > k_ball_home_radius_squared)
			{
				result = true;
			}
		}
	}
	return result;
}

// Ignores round state changes under the default rules.
// @retail 0x72c70
void c_game_engine::on_round_state_changed(long round_state)
{
}

/* A callback that does nothing. In the original it is the same code as c_game_engine::on_round_state_changed. */
void __stdcall callback_ignore_argument(dword unused)
{
}

// Returns the type of record that carries Slayer match settings between machines.
// @retail 0x99810
long c_game_engine::get_simulation_entity_type()
{
	// Slayer inherits this entity type. Oddball overrides it and inherits get_type() below.
	return _simulation_entity_slayer_globals;
}

// Returns Oddball as the default game type for equipment rules.
// @retail 0x9a280
long c_game_engine::get_type()
{
	return _match_engine_oddball;
}

// Leaves the game state unchanged when this machine takes charge.
// The default rules have no extra state to restore.
void c_game_engine::on_authority_transfer()
{
}

// Returns zero because the default rules recognize no event message tokens.
// On zero the caller copies as much of the token as fits. Overrides write replacement text
// and return its length. Territories returns the space left if formatting fails.
// @retail 0x241510
long c_game_engine::get_event_token_text(
	long token_address, long token_length, long event_address, long destination_address, long remaining)
{
	return 0;
}

// Accepts the round without further setup.
// @retail 0x24dc40
bool c_game_engine::prepare_round()
{
	return true;
}

// Leaves the list of spawn influences unchanged. These are places that make the spawn points near them more or
// less likely for a player. A game mode can add its own, as Oddball does for its balls.
// @retail 0x24dc50
void c_game_engine::add_spawn_influences(long player_index, long list_pointer)
{
}

// Returns the number of ticks left in the round unchanged. A game mode can override this to extend the round.
// @retail 0x24dd40
long c_game_engine::get_round_ticks_remaining(long ticks_remaining, bool updates_overtime, bool allows_overtime)
{
	return ticks_remaining;
}

// Returns NONE because the default rules track no top scorer for an objective.
// @retail 0x24dd60
long c_game_engine::get_objective_top_scorer(long object_index)
{
	return NONE;
}

// Treats different teams as enemies.
// @retail 0x24dd70
bool c_game_engine::teams_are_hostile(short team, short other_team)
{
	return team != other_team;
}

// Returns NONE to keep the usual kill announcement.
// A game mode can return a different event to replace it.
// @retail 0x24dd90
long c_game_engine::get_kill_event(long attacker_index, long victim_index, bool kill_uncredited)
{
	return NONE;
}

// Tells whether a player has the requested bonus. By default the variant gives each bonus to everyone or no one.
// @retail 0x24dda0
bool c_game_engine::player_has_bonus(long player_index, long bonus_type)
{
	bool result = false;
	if (bonus_type == _player_bonus_extra_damage)
		result = options()->variant_flags.has_damage_bonus;
	else if (bonus_type == _player_bonus_damage_resistance)
		result = options()->variant_flags.has_damage_resistance;
	else if (bonus_type == _player_bonus_camouflage)
		result = options()->variant_flags.camouflage_enabled;
	return result;
}

// The default rules supply no player status message and allow a shared message.
// @retail 0x24de40
long c_game_engine::get_player_status_message(long player_index, byte *allow_shared_message)
{
	*allow_shared_message = true;
	return NONE;
}

// Initializes the player state sent to clients. The speed factor is 1, no betrayer is recorded
// and all other fields are zero.
// @retail 0x24de50
void c_game_engine::initialize_player_state(long player_slot, long state_size, s_player_update *state)
{
	memset(state, 0, sizeof(s_player_update));
	state->speed_scale = 1.0f;
	state->betrayer_slot_index = NONE;
}

// Initializes the match state sent to clients. No base has a team assigned.
// All other fields are zero.
// @retail 0x24e320
void c_game_engine::initialize_shared_settings(s_engine_settings *settings)
{
	memset(settings, 0, sizeof(s_engine_settings));
	// All bits set gives every base the team index NONE.
	memset(&settings->team_designators, 0xff, sizeof(settings->team_designators));
}

// Compares settings, the saved copy, with the match for each group that mask requests (k_match_update_...).
// Copies a group that differs into settings and adds its bit to *changed, which marks it for transmission.
// Bits already set in *changed stay set.
// @retail 0x24e360
void c_game_engine::build_shared_settings(byte mask, dword *changed, s_engine_settings *settings)
{
	s_multiplayer_match_state *match = g_multiplayer_match_state;

	// Team changes travel with the full set of base assignments.
	if (mask & k_match_update_teams)
	{
		if (settings->chosen_teams != match->chosen_teams || settings->assigned_bases != match->assigned_bases ||
			settings->selectable_teams != match->selectable_teams ||
			settings->playing_teams != match->playing_teams || settings->participating_teams != match->participating_teams ||
			memcmp(&settings->team_designators, &match->base_teams, sizeof(s_team_designator_map)) != 0)
		{
			settings->chosen_teams = match->chosen_teams;
			settings->assigned_bases = match->assigned_bases;
			settings->selectable_teams = match->selectable_teams;
			settings->playing_teams = match->playing_teams;
			settings->participating_teams = match->participating_teams;
			settings->team_designators = match->base_teams;
			*changed |= k_match_update_teams;
		}
	}
	// Round state and game over have separate update bits.
	if (mask & k_match_update_round_state)
	{
		if (settings->round_state != match->round_state)
		{
			settings->round_state = (byte)match->round_state;
			*changed |= k_match_update_round_state;
		}
	}
	if (mask & k_match_update_game_finished)
	{
		if ((bool)settings->game_finished != match->has_finished)
		{
			settings->game_finished = match->has_finished != 0;
			*changed |= k_match_update_game_finished;
		}
	}
	if (mask & k_match_update_round_number)
	{
		if (settings->current_round != match->current_round_index)
		{
			settings->current_round = match->current_round_index;
			*changed |= k_match_update_round_number;
		}
	}
	if (mask & k_match_update_round_clock)
	{
		if (settings->round_timer != match->round_time)
		{
			settings->round_timer = match->round_time;
			*changed |= k_match_update_round_clock;
		}
	}
}

// Applies the selected match settings from the host and always returns true.
// Receiving the finish flag starts the countdown if it has not already started,
// regardless of the value sent with the flag.
// @retail 0x24e490
bool c_game_engine::apply_shared_settings(byte mask, s_engine_settings *settings)
{
	if (mask & k_match_update_teams)
	{
		s_multiplayer_match_state *match = g_multiplayer_match_state;
		match->chosen_teams = settings->chosen_teams;
		match->assigned_bases = settings->assigned_bases;
		match->selectable_teams = settings->selectable_teams;
		match->playing_teams = settings->playing_teams;
		match->participating_teams = settings->participating_teams;
		match->base_teams = settings->team_designators;
		players_reapply_configurations();
		game_results_mark_active_teams();
	}
	s_multiplayer_match_state *match = g_multiplayer_match_state;
	if (mask & k_match_update_round_state)
	{
		if (match->round_state != settings->round_state)
		{
			game_engine_on_round_state_changed(settings->round_state);
			match = g_multiplayer_match_state;
			match->round_state = settings->round_state;
		}
	}
	if (mask & k_match_update_game_finished)
		game_finish_countdown_start();
	if (mask & k_match_update_round_number)
		match->current_round_index = settings->current_round;
	if (mask & k_match_update_round_clock)
		match->round_time = settings->round_timer;
	return true;
}

// Applies the selected fields from the host and returns true if the player slot is occupied.
// An empty or invalid slot rejects the update.
// @retail 0x24e0e0
bool c_game_engine::apply_player_update(short player_slot, dword mask, long state_size, s_player_update *update)
{
	long slot = player_slot;
	s_player_datum *player = player_try_get(slot);
	bool result = false;

	if (player)
	{
		// Restart the respawn and death marker timers even if the host repeats the position.
		if (mask & k_player_update_death_marker_flag)
		{
			player->respawn_ticks = update->death_marker_duration_ticks;
			g_multiplayer_match_state->players[slot].death_marker_duration_ticks = (word)update->death_marker_duration_ticks;
			g_multiplayer_match_state->players[slot].death_marker_remaining_ticks = (word)update->death_marker_duration_ticks;
			g_multiplayer_match_state->players[slot].death_position = update->death_position;
			if (fabs(g_multiplayer_match_state->players[slot].death_position.x - g_game_engine_invalid_death_position.x) <
					k_death_position_epsilon &&
				fabs(g_multiplayer_match_state->players[slot].death_position.y - g_game_engine_invalid_death_position.y) <
					k_death_position_epsilon &&
				fabs(g_multiplayer_match_state->players[slot].death_position.z - g_game_engine_invalid_death_position.z) <
					k_death_position_epsilon)
				g_multiplayer_match_state->players[slot].has_death_marker = 0;
			else
				g_multiplayer_match_state->players[slot].has_death_marker = 1;
		}
		if (mask & k_player_update_speed_multiplier_flag)
			*(long *)&player->speed_scale = update->speed_scale_bits;
		if (mask & k_player_update_marker_activity_flag)
			g_multiplayer_match_state->players[slot].marker_activity = update->marker_activity;
		if (mask & k_player_update_teleporter_warning_flag)
		{
			if (update->has_teleporter_warning)
				player->flags_word |= (long)k_player_blocking_teleporter_flag;
			else
				player->flags_word &= ~(long)k_player_blocking_teleporter_flag;
		}
		if (mask & k_player_update_connection_statistics_flag)
			memcpy(&g_multiplayer_match_state->connection_statistics[slot],
				update->connection_statistics, sizeof(update->connection_statistics));
		if (mask & k_player_update_lives_flag)
			player->remaining_life_count = update->remaining_life_count;

		// Only the slot travels over the network. Rebuild the index with the local identifier.
		if (mask & k_player_update_betrayer_flag)
		{
			long betrayer_slot = update->betrayer_slot_index;
			s_player_datum *betrayer = player_try_get(betrayer_slot);
			long betrayer_index = NONE;
			if (betrayer)
			{
				betrayer_index = NONE;
				// Keep the second lookup to match the original's code.
				if (betrayer_slot != NONE)
					betrayer_index = (((s_player_datum *)(g_player_records->data +
						g_player_records->size * betrayer_slot))->identifier << k_record_pool_salt_shift) | betrayer_slot;
			}
			player->betrayer_player_index = betrayer_index;
		}
		if (mask & k_player_update_respawn_seconds_flag)
			player->respawn_seconds = update->respawn_seconds;
		if (mask & k_player_update_vehicle_ban_flag)
		{
			if (update->has_vehicle_entry_ban)
				player->flags_word |= (long)k_player_vehicle_ban_flag;
			else
				player->flags_word &= ~(long)k_player_vehicle_ban_flag;
		}
		if (mask & k_player_update_connected_flag)
		{
			if (update->connected)
				player->flags_word |= (long)k_player_connected_flag;
			else
				player->flags_word &= ~(long)k_player_connected_flag;
		}
		if (mask & k_player_update_respawn_hold_flag)
		{
			if (update->respawn_held)
				player->flags_word |= (long)k_player_respawn_hold_flag;
			else
				player->flags_word &= ~(long)k_player_respawn_hold_flag;
		}
		result = true;
	}
	return result;
}

// Returns true only for selector 1 in Slayer. Capture the Flag and Assault accept 0 in the same
// virtual function slot (34). What the selector represents is unknown.
// @retail 0x2bc1a0
bool c_kill_scoring_engine::accepts_selector(long selector)
{
	bool result = false;

	switch (selector)
	{
	case 1:
		result = true;
		break;
	}
	return result;
}

// Scores a Slayer kill, betrayal or suicide except on distributed clients. A credited kill gives the killer a point.
// An uncredited one costs the killer a point: a betrayal always, a suicide only if the variant asks for it.
// If the victim left, skip the killer's base score or penalty but still apply any death penalty.
// The variant can add a bonus point for a kill award, such as a headshot or a streak (_kill_award_... in
// game_engine_shared_rules.cpp), and another for killing a player in the lead. The two bonuses can stack.
// A win can end the round before later score changes.
// @retail 0x2bc000
void c_kill_scoring_engine::on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award)
{
	if (options()->simulation_mode != _simulation_distributed_client)
	{
		if (killer != NONE && !(PLAYER_DATUM_AT(victim)->flags_word & k_player_has_left_flag))
		{
			if (!kill_uncredited)
				game_engine_add_player_score(1, killer);
			else if (victim != killer || (options()->engine_flags & k_slayer_suicide_penalty_flag))
				game_engine_add_player_score(k_slayer_point_penalty, killer);
		}
		if (options()->engine_flags & k_slayer_death_penalty_flag)
			game_engine_add_player_score(k_slayer_point_penalty, victim);
		if (options()->engine_flags & k_slayer_bonus_points_flag)
		{
			long bonus_points = 0;
			if (kill_award != NONE && kill_award >= 0 && kill_award <= k_last_bonus_award)
				bonus_points = 1;
			if (killer != NONE && killer != victim && !kill_uncredited)
			{
				long excluded_team;
				if (game_engine_is_team_game())
					excluded_team = PLAYER_DATUM_AT(killer)->team;
				else
					excluded_team = NONE;
				long victim_rank = game_engine_get_player_rank(victim, excluded_team, _rank_current_round);
				// Count players ahead of the victim after scoring, excluding the killer's team or, in individual games,
				// teamless players. Dividing by two drops the tie bit, so a joint leader also earns the killer a bonus.
				if (victim_rank / 2 == 0)
					bonus_points++;
			}
			game_engine_add_player_score(bonus_points, killer);
		}
	}
}

// Clears the Oddball state, looks for up to three home markers and always returns true.
// The search can find fewer markers than the number of balls in the variant.
// @retail 0x2bc2e0
bool c_ball_possession_engine::initialize_for_map()
{
	s_game_type_state_prefix *state = &g_multiplayer_match_state->game_type_state;
	memset(state, 0, sizeof(s_game_type_state_prefix));
	g_oddball_game_state = (s_oddball_state *)state;
	// The marker array starts inside the match storage used for Oddball.
	long *home_markers = g_oddball_game_state->home_marker_indices;
	home_markers[0] = NONE;
	home_markers[1] = NONE;
	home_markers[2] = NONE;
	// Home markers require team designator 8. NONE accepts any marker number.
	marker_find_matching(0, 0.0f, _scenario_marker_oddball_spawn, k_oddball_home_team_designator, NONE,
		k_maximum_balls, home_markers, 0.0f);
	return true;
}

// Sends the opening Oddball message to the player who just became ready.
// Distributed clients leave this to the host.
// @retail 0x2bc370
void c_ball_possession_engine::on_player_ready(long player_index)
{
	if (options()->simulation_mode != _simulation_distributed_client)
	{
		s_event event;
		// Set the recipient directly so the opening message goes to just this player.
		event.type = _game_event_group_oddball;
		event.subtype = _oddball_event_player_ready;
		event.recipient_player_index = player_index;
		event.cause_player_index = NONE;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.display_count = 0;
		event.territory_index = NONE;
		simulation_event_send_game_engine(&event);
		game_engine_event_dispatch(&event);
	}
}

// Gives the player's speed multiplier. Only ball carriers use the speed set by the variant.
// @retail 0x2bc3d0
real c_ball_possession_engine::get_player_speed_multiplier(long player_index)
{
	real result = 1.0f;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
	{
		switch (options()->ball_carrier_speed)
		{
		case _carrier_speed_normal:
			result = 1.0f;
			break;
		case _carrier_speed_fast:
			result = k_carrier_speed_fast_multiplier;
			break;
		default:
			result = k_carrier_speed_slow_multiplier;
			break;
		}
	}
	return result;
}

// Starts the ball slot's one-second scoring timer on pickup.
// Announces player pickups except on distributed clients.
// @retail 0x2bc420
void c_ball_possession_engine::on_objective_picked_up(long item_index, long unit_index)
{
	// The pickup and drop paths keep their separate object lookups to match the original code.
	s_record_pool *objects = g_object_headers;
	long ball_index = ((s_weapon_firing_view *)
		((s_object_header_datum *)objects->data)[item_index & k_object_pool_index_mask].object)->objective_index;

	if (ball_index >= 0 && ball_index < k_maximum_balls)
	{
		g_oddball_game_state->next_point_ticks[ball_index] = (char)g_game_time_globals->ticks_per_second;
		if (unit_index != NONE)
		{
			s_unit_record *carrier = (s_unit_record *)((s_object_header_datum *)objects->data)[unit_index & k_object_pool_index_mask].object;

			if (carrier->controlling_player != NONE)
			{
				long carrier_player = carrier->controlling_player;
				s_event event;

				game_engine_event_initialize_inline(&event, _game_event_group_oddball, _oddball_event_picked_up);
				event.cause_player_index = carrier_player;
				event.cause_team = event_player_get(carrier_player)->team;
				game_engine_event_send(&event);
			}
		}
	}
}

// Stops the ball slot's scoring timer on drop, even without a player carrier.
// Announces player drops except on distributed clients.
// The drop leaves the count of scoring intervals (possession_intervals) alone. oddball_update_ball resets it
// when it finds no player carrier.
// @retail 0x2bc4f0
void c_ball_possession_engine::on_objective_dropped(long item_index, long unit_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	long ball_index = ((s_weapon_firing_view *)headers[item_index & k_object_pool_index_mask].object)->objective_index;

	if (ball_index >= 0 && ball_index < k_maximum_balls)
	{
		if (unit_index != NONE)
		{
			s_unit_record *carrier = (s_unit_record *)headers[unit_index & k_object_pool_index_mask].object;

			if (carrier->controlling_player != NONE)
			{
				long carrier_player = carrier->controlling_player;
				s_event event;

				game_engine_event_initialize_inline(&event, _game_event_group_oddball, _oddball_event_dropped);
				event.cause_player_index = carrier_player;
				event.cause_team = event_player_get(carrier_player)->team;
				game_engine_event_send(&event);
			}
		}
		g_oddball_game_state->next_point_ticks[ball_index] = NONE;
	}
}

// Caps a ball carrier's active camouflage at half strength unless the carrier rules grant camouflage.
// Distributed clients leave this to the host.
// @retail 0x2bc920
void c_ball_possession_engine::update_player(long player_index)
{
	if (PLAYER_DATUM_AT(player_index)->unit_index != NONE)
	{
		if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
		{
			c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
			if (!engine->player_has_bonus(player_index, _player_bonus_camouflage))
			{
				if (options()->simulation_mode != _simulation_distributed_client)
					player_weaken_camouflage(player_index);
			}
		}
	}
}

// Updates each configured ball with a home marker or tries to spawn it if its entry is missing.
// Runs once per tick. Distributed clients leave this to the host.
// @retail 0x2bcbb0
void c_ball_possession_engine::update()
{
	if (options()->simulation_mode != _simulation_distributed_client)
	{
		for (long i = 0; i < options()->ball_count; i++)
		{
			if (g_oddball_game_state->home_marker_indices[i] != NONE)
			{
				if (game_engine_find_objective_entry((short)i))
					oddball_update_ball(i);
				else
					oddball_spawn_ball(i);
			}
		}
	}
}

// Copies the localized Oddball and King of the Hill score heading.
// Supply k_localized_text_capacity UTF-16 code units including the terminator.
// Unavailable text data leaves the buffer unchanged. A missing entry gives an empty string.
// @retail 0x2bd910
void c_oddball_hill_engine_base::format_score_column_label(long buffer_address)
{
	s_tag_header_globals *view = g_globals_tag;

	if (view && view->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals *tag = (s_multiplayer_globals *)g_tag_instances[view->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
		long string_list = tag->universal->string_list_tag_index;
		if (string_list != NONE)
			localized_text_copy(string_list, _oddball_hill_score_column_label, (word *)buffer_address);
	}
}

// Draws ball and teammate markers on a local player's HUD. The variant's ball_marker_mode selects the balls.
// _ball_marker_loose_or_enemy marks balls without a player carrier and balls held by enemies.
// _ball_marker_loose_only marks only balls without a player carrier.
// _ball_marker_teammates_only and _ball_marker_hidden give balls no marker of their own.
// In team games every mode but _ball_marker_hidden adds a ball icon to the marker of a teammate who carries a ball.
// @retail 0x2bc6e0
void c_ball_possession_engine::draw_player_hud(long local_user_index)
{
	long player_index = NONE;

	if (local_user_index != NONE)
	{
		player_index = g_local_player_assignments->players_by_user[local_user_index];
	}
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long marker_mode = options()->ball_marker_mode;
	long ball_count = options()->ball_count;
	s_color_bits color;
	s_hud_marker hud_marker;

	// A unit without a player counts as no carrier.
	for (long ball_index = 0; ball_index < ball_count; ball_index++)
	{
		s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

		ball_marker_color(ball_index, &color);
		if (entry)
		{
			switch (marker_mode)
			{
			case _ball_marker_loose_or_enemy:
				// Only this mode also marks enemy carriers.
				if (entry->carrier_player_index != NONE &&
					!game_engine_teams_are_hostile(PLAYER_DATUM_AT(entry->carrier_player_index)->team, player->team))
				{
					continue;
				}
				break;
			case _ball_marker_loose_only:
				if (entry->carrier_player_index != NONE)
				{
					continue;
				}
				break;
			default:
				continue;
			}
			if (marker_build_for_item(&hud_marker, &color, entry->object_index))
			{
				hud_marker_draw(&hud_marker);
			}
		}
	}
	// Teammates keep their markers even when balls are hidden.
	if (player_index != NONE && game_engine_is_team_variant() && player->unit_index != NONE)
	{
		// player_iterator_next takes the iterator as a long pointer.
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long other_player_index = iterator.datum_index;

			if (other_player_index != player_index)
			{
				if (!game_engine_teams_are_hostile(iterator.player->team, player->team))
				{
					if (player_marker_build(other_player_index, &hud_marker))
					{
						long ball_object_index = player_find_unit_item_of_type(other_player_index, _weapon_objective_ball);

						// Every mode but hidden adds the ball to its carrier's marker.
						if (ball_object_index != NONE && marker_mode != _ball_marker_hidden)
						{
							long ball_index = ((s_weapon_firing_view *)OBJECT_DATUM_AT(ball_object_index))->objective_index;

							ball_marker_color(ball_index, &color);
							marker_add_ball_icon(&hud_marker, &color);
						}
						hud_marker_draw(&hud_marker);
					}
				}
			}
		}
	}
}
