// @flags /O2 /arch:SSE /Gr
/* What all multiplayer game engines share: teams, rounds, the round clock, scores, lives and respawns, map
   items, objectives, player bonuses and equipment, damage and deaths, the log of a player's shots, status messages
   and the values that the heads-up display (HUD) and the scoreboard show. It also draws the names over the players'
   heads and the fade to black. A game engine has the rules of one game type, such as Slayer.
   The engine of the running game type is asked through c_game_engine_interface.
   Start at game_engine_start_game, near the end, for the first round and the match's simulation entities.
   game_engine_prepare_round sets up each round, game_engine_player_death handles a kill and
   game_engine_update_map_items puts new weapons and vehicles on the map.
   This file also defines g_object_deletion_callback_table. It lists the functions the game calls when
   it deletes any object, including the function that removes an objective item from the match.
   In a distributed game the host runs most rules. Distributed clients predict what happens and take the results
   from the host. Synchronous clients run the ticks the host sends them.
   A simulation entity holds the state shared across machines for one object, player or part of the match.
   A dirty field is one the host must check for changes.
   A variant is the set of options for a match. A unit is a biped or vehicle a player can control.
   The statborg is the table of scores and other statistics of the players and teams.
   s_statborg_columns views the same rows as arrays of shorts for changing a column by number.
   The results recorder keeps separate counters for the postgame report.
   A tag is a named block of game data stored in the map.
   A local such as count_reference holds the address of an argument. This keeps the argument's stack slot
   available for later reads. */

#include "items.h"
#include "tag_groups.h"
#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "object_placement_data.h"
#include "projection_storage.h"
#include "player_datum.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "unit_player_and_surface_entities.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "player_update_fields.h"
#include "unit_weapon_views.h"
#include "camera_storage.h"
#include "game_state_memory.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_shared_rules.h"
#include "game_engine_globals_update.h"
#include "hud_status.h"
#include "game_results_snapshot.h"
#include "game_engine_events.h"
#include "slot_handler.h"
#include <string.h>
#include "unicode_characters.h"
#include "hud_marker.h"
#include <math.h>
#include "render_device.h"
#include "x87_round.h"
#include "object_render_cache.h"
#include "unit_object_type.h"
#include "object_transforms.h"
#include "object_attachment.h"
#include "object_lighting_cache.h"
#include "game_engine_event_responses.h"
#include "game_engine_statistics_access.h"
#include "player_queries.h"
#include "simulation_entity_create.h"
#include "player_interaction.h"
#include "player_spawn_influences.h"
#include "teleporters.h"
#include "game_event_sounds.h"
#include "game_results_record_and_updates.h"
#include "juggernaut.h"
#include "game_engine_respawn_rules.h"
#include "units.h"
#include "game_results_recording.h"
#include "object_deletion.h"
#include "dynamic_lights.h"
#include "ai_object_deletion.h"
#include "first_person_users.h"
#include "hs_script_execution.h"
#include "effect_instances.h"
#include "game_allegiances.h"
#include "simulation_objects.h"
#include "game_loop.h"
#include "game_engine_scoreboard.h"
#include "item_abandonment_tests.h"
#include "game_engine_round_clock.h"
#include "player_betrayal_prompt.h"
#include "player_marker_activity.h"
#include "unicode_string_format.h"
#include "object_list_creation.h"
#include "multiplayer_score_tracking.h"
#include "unicode_strings.h"
#include "game_engine_state_queries.h"
#include "player_powerup_time.h"
#include "damage.h"
#include "player_lifecycle.h"
#include "simulation_event_senders.h"
#include "object_queries.h"
#include "localized_string_tables.h"
#include "game_time_conversion.h"
#include "game_engine_defaults.h"
#include "player_hud_markers.h"
#include "color_packing.h"
#include "game_engine_team_lookup.h"
#include "ctf_assault.h"
#include "game_engine_markers.h"
#include "game_engine_team_color.h"
#include "local_player_lookup.h"
#include "game_engine_standings.h"
#include "multiplayer_starting_weapons.h"
#include "text_layout.h"
#include "render_light_setup.h"
#include "user_interface_text_parser.h"
#include "object_creation.h"
#include "euler_vector_conversion.h"
#include "breakable_surface_state.h"
#include "decal_records.h"
#include "contrail_points.h"
#include "devices.h"
#include "sound_playback.h"
#include "scenario_object_placement.h"
#include "weapons.h"
#include "tag_links.h"
#include "game_variant_validation.h"
#include "player_slots.h"
#include "simulation_types.h"
#include "simulation_object_state.h"
#include "simulation_entity_identifier.h"
#include "data_iterator.h"
#include "weapon_definition.h"
#include "object_lighting_update.h"
#include "player_team_colors.h"
#include "object_iterator.h"
#include "object_markers.h"
#include <wchar.h>
#include "font_loading.h"
#include "render_view_records.h"
#include "text_style_clear.h"
#include "interface_draw_inputs.h"
#include "simulation_view_records.h"
#include "replication_entity_channel.h"
#include "layout_checks.h"
#include "network_session_description.h"
#include "value_limits.h"

enum
{
	k_team_mask_bits = 16,
	k_shot_log_seconds = 60,
	k_connection_update_seconds = 3,

	/* s_game_engine_globals::flags: how many players the match started with. */
	k_at_least_seven_players = 2,
	k_at_least_five_players = 4,
	k_at_least_nine_players = 8,

	k_objective_has_carrier = 0x80,  /* s_engine_object::weapon_status_flags, the bit of has_carrier */

	/* What two bits of s_current_game::engine_flags mean in Juggernaut. */
	k_juggernaut_extra_shields = 1 << _variant_objective_overtime_bit,
	k_juggernaut_infinite_ammunition = 1 << _variant_retained_charge_bit,

	/* g_spawn_influence_definitions */
	k_spawn_influence_word_count = 0x29,
	k_preserved_influence_words = 2
};

enum
{
	/* Seconds left on the round clock when a warning is announced. */
	k_warning_10_seconds = 10,
	k_warning_30_seconds = 30,
	k_warning_one_minute = 60,
	k_warning_5_minutes = 300,
	k_warning_15_minutes = 900,
	k_warning_30_minutes = 1800,

	/* Rows of g_game_results_statistic_table. */
	k_flag_points_stat = 0xe,
	k_ball_points_stat = 0x17,
	k_assault_points_stat = 0x12,
	k_rounds_won_counter = 6,

	k_team_change_respawn_seconds = 2,
	k_respawn_first_notice_seconds = 3,
	k_respawn_second_notice_seconds = 2
};

enum
{
	k_seat_delay_seconds = 2,
	k_maximum_respawn_seconds = 0x3ff,
	k_respawn_stagger_ticks = 32,
	k_last_unstaggered_spawn_tick = 3,
	k_short_notice_seconds = 3,
	k_countdown_notice_threshold = 5,
	k_scoreboard_button = 5,
	k_scoreboard_scroll_axis = 3,
	k_scoreboard_delay_seconds = 3,
	k_alive_timer_limit = 0x7f,
	k_show_scoreboard_before_spawn_seconds = 1,
	k_silent_team_change_through_tick = 1,
	k_large_game_grenade_limit = 1,
	k_default_grenade_limit = 2
};

#define k_geometry_wait_seconds 3.0f
#define k_camouflage_renewal_seconds 0.5f
#define k_join_notice_delay_seconds 1.0f
#define k_vehicle_ban_seconds 2.0f
#define k_minimum_respawn_seconds 1.0f
#define k_bonus_damage_multiplier 1.5f
#define k_spawn_protection_damage_scale 0.1f
#define k_scoreboard_open_seconds 0.25f
#define k_scroll_axis_scale 3.0518509447574615e-05f
#define k_scroll_pixels_per_second 240.0f
#define k_border_phase_per_second 3.1415927f
#define k_camouflage_fade_rate 0.25f
#define k_camouflage_strength_cap 0.5f
#define k_speed_recovery_per_second 0.15f
#define k_label_fade_exponent 1.9f
#define k_name_opacity_scale 0.00390625f
#define k_name_height_adjustment 0.05f
#define k_name_half_width 300.0f
#define k_empty_team_score 0x80000000

/* Subtypes of the event group _game_event_group_general. globals.h has the two about a respawn, and
   game_engine_shared_rules.h those that other files share. Files with an event of their own number it themselves. */
enum
{
	_match_event_kill = 0,
	_match_event_suicide = 1,
	_match_event_betrayal = 2,
	_match_event_left = 11,
	_match_event_joined = 12,
	_match_event_no_attacker = 13,
	_match_event_thirty_minutes = 14,
	_match_event_fifteen_minutes = 15,
	_match_event_five_minutes = 16,
	_match_event_one_minute = 17,
	_match_event_time_up = 18,
	_match_event_rejoined = 24,
	_match_event_round_end = 31,
	_match_event_thirty_seconds = 32,
	_match_event_ten_seconds = 33,
	_match_event_fatal_fall = 34,
	_match_event_collision = 35,
	_match_event_melee = 36,
	_match_event_stuck = 41,
	_match_event_sniper_kill = 42,
	_match_event_stealth = 43,
	_match_event_boarding = 44
};

/* An object, with the fields of units and items that this file reads. netgame_entry is the map item placement
   that created it, or NONE. For an item, unit_index is the unit that holds it. For a unit, player_index
   is the controlling player or NONE.
   Casts to s_unit_record expose unit fields beyond this view, such as the seat and camouflage strength. */
struct s_engine_object
{
	long definition_index;
	byte unknown04[0x30 - 4];
	point3f bounds_center;
	byte unknown3c[0xaa - 0x3c];
	byte type;
	byte unknownab[0xaf - 0xab];
	char netgame_entry;
	byte unknownb0[0xd4 - 0xb0];
	long simulation_index;
	byte unknownd8[0x10a - 0xd8];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	union
	{
		byte item_flags;
		struct
		{
			word is_carried : 1;
			word is_stowed : 1;
			word was_picked_up : 1;
			word : 13;
		};
	};
	byte unknown12e[0x13c - 0x12e];
	long player_index;
	byte unknown140[0x14c - 0x140];
	long ignore_object_index;
	long cleanup_start_time;
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		byte weapon_status_flags;
		struct
		{
			word unknown16c : 6;
			word is_objective : 1;
			word has_carrier : 1;
		};
	};
	byte unknown16e[0x17e - 0x16e];
	short objective_slot;
};

CHECK_SIZE(s_engine_object, 0x180);
CHECK_OFFSET(s_engine_object, bounds_center, 0x30);
CHECK_OFFSET(s_engine_object, ignore_object_index, 0x14c);
CHECK_OFFSET(s_engine_object, cleanup_start_time, 0x150);
CHECK_OFFSET(s_engine_object, unit_index, 0x154);
CHECK_OFFSET(s_engine_object, weapon_status_flags, 0x16c);

// Moves an objective item to a point when an engine is active. If it has a carrier, requests a drop
// first and moves the item even if the drop fails.
// @retail 0x15e360
void game_engine_return_objective(point3f const *point, long object_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		s_engine_object *object = (s_engine_object *)OBJECT_DATUM_AT(object_index);
		if (TEST_FIELD_BIT(object->has_carrier))
			unit_drop_weapon(object->unit_index, object_index, true);
		object_set_position_and_axes(object_index, point, g_real_math_forward3d, g_real_math_up3d, NULL, false);
		object_reset_for_teleport(object_index);
		long cache_index = object_cached_state_acquire(object_index);
		if (cache_index != NONE)
			((s_object_drawing_state *)g_object_lighting_cache_pool->data)[cache_index & k_record_pool_index_mask].has_light = false;
		object->cleanup_start_time = NONE;
		object->ignore_object_index = NONE;
	}
}

/* A player of g_player_records. flags takes k_player_connected_flag, k_player_has_left_flag,
   k_player_vehicle_ban_flag (the player may not enter a vehicle for now) and k_player_respawn_hold_flag (a rule holds
   the respawn back). */
struct s_engine_player
{
	short salt;  /* The high half of the player index changes when a slot is reused. */
	word flags;
	byte unknown04[0x28 - 4];
	short local_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x44 - 0x30];
	word name[s_player_datum::k_name_capacity];
	union
	{
		s_player_appearance appearance;
		struct
		{
			byte colors[k_appearance_colors];
			char model;
		};
	};
	byte unknown94[0xc0 - 0x94];
	char team;
	char handicap;
	byte unknownc2[0x164 - 0xc2];
	long respawn_ticks;
	long respawn_penalty_ticks;
	byte unknown16c[4];
	long respawn_seconds;
	byte unknown174[0x180 - 0x174];
	short vehicle_entry_ban_ticks;
	byte unknown182[0x194 - 0x182];
	long spawn_protection_ticks;
	byte unknown198[0x1a7 - 0x198];
	char dead_ticks;
	char alive_ticks;
	byte unknown1a9[0x1ac - 0x1a9];
	short remaining_life_count;
	byte unknown1ae[6];
	long death_round_ticks;
	byte unknown1b8[0x1d8 - 0x1b8];
	s_player_shot shot_log[s_player_datum::k_shot_log_capacity];
	byte unknown218[0x21c - 0x218];
};

CHECK_SIZE(s_engine_player, 0x21c);
CHECK_OFFSET(s_engine_player, name, 0x44);
CHECK_OFFSET(s_engine_player, appearance, 0x84);
CHECK_OFFSET(s_engine_player, model, 0x88);
CHECK_OFFSET(s_engine_player, respawn_penalty_ticks, 0x168);
CHECK_OFFSET(s_engine_player, death_round_ticks, 0x1b4);

/* Walks the player records. player_index includes the slot's identifier. player_slot is the slot alone.
   These correspond to datum_index and index in s_player_iterator.
   player_iterator_next skips players who have left. player_iterator_next_with_unit includes them
   if they still have a unit. Both functions take the iterator's address as a pointer to long. */
struct s_engine_player_iterator
{
	s_engine_player *player;
	s_record_pool *data;
	long player_index;
	long player_slot;
};

/* One slot in the starting roster. The active byte is separate from the flag for having left. */
struct s_options_player
{
	bool active;
	byte unknown01[0x98 - 1];
	char team;
	byte unknown99[0xe4 - 0x99];
};

/* Match options and starting roster. reset_map_each_round asks for a full map reset each round. Even then, cleanup
   can spare objective weapons, and distributed clients remove only unreplicated objects. See
   game_engine_clear_map_for_round. friendly_fire lets teammates hurt each other. Times are in seconds. A round time or
   life count of zero means no limit. A team limit of zero means eight. simulation_mode is one of the _simulation_
   values in game_loop.h. */
struct s_engine_options
{
	byte unknown00[0xc];
	char simulation_mode;
	byte unknown0d[0x184 - 0xd];
	dword : 3;
	dword reset_map_each_round : 1;
	dword : 3;
	dword friendly_fire : 1;
	dword allow_shield_pickup : 1;
	dword allow_camouflage_pickup : 1;
	dword allow_grenade_pickups : 1;
	dword : 21;
	byte unknown188[0x190 - 0x188];
	long maximum_round_time;
	byte unknown194[0x1b8 - 0x194];
	long starting_life_count;
	long respawn_delay_time;
	byte unknown1c0[4];
	long shield_mode;
	byte unknown1c8[0x1f0 - 0x1c8];
	long maximum_teams;
	byte unknown1f4[0x2dc - 0x1f4];
	s_options_player players[k_variant_player_limit];
};

dword g_spawn_influence_definitions[k_spawn_influence_word_count];
s_local_engine_state g_game_engine_local_state;

void game_engine_choose_teams(void);
void game_engine_update_teams_with_players(void);

// Returns the match rules and starting roster in the current game.
// This view names the pickup flags, shield mode, team limit and starting teams.
static inline s_engine_options *engine_options()
{
	return (s_engine_options *)g_current_game;
}

// Allocates and clears the match state with no engine selected. Also clears the spawn influence settings
// (player_spawn_influences.cpp) except their first two words, which are unused.
// @retail 0x157450
void game_engine_state_allocate(void)
{
	s_multiplayer_match_state *match = (s_multiplayer_match_state *)game_state_reserve_block("unknown", "unknown", sizeof(s_multiplayer_match_state));

	memset(match, 0, sizeof(*match));
	memset(g_spawn_influence_definitions + k_preserved_influence_words, 0,
		(k_spawn_influence_word_count - k_preserved_influence_words) * sizeof(dword));
	g_multiplayer_match_state = match;
	match->engine_index = NONE;
}

// Forgets the objects of all map item placements, except on a distributed client.
// @retail 0x15ace0
void game_engine_clear_map_item_entries(s_netgame_entry_state *entries)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_loaded_scenario *scenario = g_scenario;

		memset(entries, 0, sizeof(s_netgame_entry_state) * k_netgame_placement_count);
		for (short i = 0; i < scenario->netgame_equipment_count; i++)
		{
			entries[i].index = NONE;
		}
	}
}

// Records which of the map's eight bases (team designators) the engine supports in a team game. Other
// games leave the mask alone. A null engine lookup during the loop accepts that base.
// @retail 0x157970
void game_engine_find_supported_teams(void)
{
	if (game_engine_is_team_variant())
	{
		word present_bases = 0;

		for (long base = 0; base < k_variant_team_limit; base++)
		{
			c_game_engine_interface *engine = game_engine_get();

			if (!engine || engine->can_use_base(base))
			{
				if (!(present_bases & (1 << base)))
				{
					present_bases |= 1 << base;
				}
			}
		}
		game_engine_multiplayer_state()->present_bases = present_bases;
	}
}

// Chooses teams if needed, assigns available bases and records which teams have players. Runs only in
// team games outside distributed client mode. There may be fewer bases than teams.
// @retail 0x1579f0
void game_engine_refresh_teams(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client && game_engine_is_team_variant())
	{
		if (game_engine_multiplayer_state()->chosen_teams == 0)
		{
			game_engine_choose_teams();
		}
		game_engine_assign_team_designators();
		game_engine_update_teams_with_players();
	}
}

// Sets up the match for a new map: clears the match and local state and, if a game type is selected, prepares its
// spawns, teleporters, sounds, items and teams. A map without multiplayer runtime data gets no engine. If the engine
// rejects the map, it is deselected before teams are assigned.
// @retail 0x1574c0
void game_engine_set_up_for_map(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_statborg *statborg;
	long index;

	memset(globals, 0, sizeof(*globals));
	memset(&g_game_engine_local_state, 0, sizeof(g_game_engine_local_state));
	globals->engine_index = g_current_game->engine_index;
	globals->globals_entity_index = NONE;
	globals->statborg_entity_index = NONE;
	memset(globals->player_entity_indices, NONE, sizeof(globals->player_entity_indices));
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		memset(statborg, 0, sizeof(*statborg));
	}

	// A map without multiplayer runtime data cannot start a match.
	if (game_engine_get())
	{
		long tag_index = g_globals_tag->multiplayer_globals_tag_index;

		if (tag_index == NONE || !((s_multiplayer_globals *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->runtime_count)
		{
			globals->engine_index = _match_engine_inactive;
		}
	}
	if (game_engine_get())
	{
		spawn_influences_initialize();
		teleporters_initialize();
		game_event_sounds_initialize();
		game_engine_clear_map_item_entries(globals->netgame_entries);
		if (!game_engine_get()->initialize_for_map())
		{
			game_engine_multiplayer_state()->engine_index = NONE;
		}
		game_engine_find_supported_teams();
		game_engine_refresh_teams();
	}
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		statborg->valid = true;
	}
	for (index = local_player_next_inline(NONE); index != NONE; index = local_player_next_inline(index))
	{
		if (index != NONE && g_local_player_assignments->players_by_user[index] != NONE)
		{
			g_game_engine_local_state.players[index].notice_type = NONE;
		}
	}
}

// Gives each chosen team a free base while there are any. The engine picks the first team, with NONE for team zero.
// Only teams with bases are selectable. Reapplying settings can kill players who change teams.
// @retail 0x157670
void game_engine_assign_team_designators(void)
{
	long team = game_engine_get()->get_first_team();
	s_game_engine_globals *globals;

	team = team == NONE ? 0 : team;
	globals = game_engine_multiplayer_state();
	globals->assigned_bases = 0;
	globals->selectable_teams = 0;
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	for (long count = 0; count < k_variant_team_limit; count++, team++)
	{
		if (team == k_variant_team_limit)
		{
			team = 0;
		}
		if (globals->chosen_teams & (1 << team))
		{
			long i;

			for (i = 0; i < s_game_engine_globals::k_team_designator_count; i++)
			{
				if ((globals->present_bases & (1 << i)) && !(globals->assigned_bases & (1 << i)))
				{
					break;
				}
			}
			if (i != s_game_engine_globals::k_team_designator_count)
			{
				globals->assigned_bases |= 1 << i;
				globals->selectable_teams |= 1 << team;
				globals->team_designators[i] = (short)team;
			}
		}
	}
	players_reapply_configurations();
	if (game_engine_get() && game_engine_multiplayer_state()->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(game_engine_multiplayer_state()->globals_entity_index, k_match_update_teams);
	}
}

// Chooses the teams of the match: every team that a player in the starting roster picked, even over the limits, and
// if there is one, further teams in order up to the smaller of the team limit and the number of usable bases.
// @retail 0x157790
void game_engine_choose_teams(void)
{
	s_engine_options *options = engine_options();
	s_game_engine_globals *globals;
	word teams = 0;
	long count = 0;
	long maximum;
	long present;
	long i;

	// Count each chosen team once, regardless of its size.
	for (i = 0; i < k_variant_player_limit; i++)
	{
		if (options->players[i].active)
		{
			short team = options->players[i].team;

			if (team != NONE && !(teams & (1 << team)))
			{
				teams |= 1 << team;
				count++;
			}
		}
	}
	// Both the variant and the available bases limit additional teams.
	maximum = engine_options()->maximum_teams;
	if (!maximum)
	{
		maximum = k_variant_team_limit;
	}
	globals = game_engine_multiplayer_state();
	present = 0;
	for (i = 0; i < k_variant_team_limit; i++)
	{
		if (globals->present_bases & (1 << i))
		{
			present++;
		}
	}
	if (maximum > present)
	{
		maximum = present;
	}
	// Leave the list empty if nobody picked a team.
	if (count > 0 && count < maximum)
	{
		for (i = 0; i < k_variant_team_limit; i++)
		{
			if (!(teams & (1 << i)))
			{
				teams |= 1 << i;
				count++;
				if (count == maximum)
				{
					break;
				}
			}
		}
	}
	globals->chosen_teams = teams;
	if (game_engine_get() && globals->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(globals->globals_entity_index, k_match_update_teams);
	}
}

// Returns a bit for each team that a player may change to, or 0 without teams.
// @retail 0x157a40
word game_engine_get_selectable_teams(void)
{
	word result = 0;

	if (game_engine_is_team_variant())
	{
		result = game_engine_multiplayer_state()->selectable_teams;
	}
	return result;
}

// Sets the death timer to zero and marks the time alive as unset for each player still in the game.
// @retail 0x157a80
void game_engine_reset_player_life_timers(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		iterator.player->dead_ticks = 0;
		iterator.player->alive_ticks = NONE;
	}
}

// Tells the current engine the map ends, then deselects it.
// Without an engine the stored index stays unchanged.
// @retail 0x157bb0
void game_engine_close_for_map(void)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
	{
		engine->dispose_from_map();
		g_multiplayer_match_state->engine_index = NONE;
	}
}

// Sets a result counter for a player slot, a team or both within the statistic's limits.
// Disabled or locked results skip both writes.
// Pass NONE to skip the player or team.
static inline void set_result_counters(long team, long player_slot, long statistic, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[statistic].minimum;
		long maximum = g_game_results_statistic_table[statistic].maximum;
		if (player_slot != NONE)
		{
			s_game_results_counter *counter = &g_game_results.counters.player_counters[player_slot][statistic];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (team != NONE)
		{
			s_game_results_counter *counter = &g_game_results.counters.team_counters[team][statistic];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Updates which teams have players and which have taken part in the match. A team stays in
// participating_teams after its last player leaves. Only playing_teams loses its bit.
// @retail 0x158140
void game_engine_update_teams_with_players(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	dword old_playing_teams = globals->playing_teams;
	dword old_participating_teams = globals->participating_teams;
	dword playing_teams = 0;
	dword teams_with_player_records = 0;
	s_record_pool_iterator iterator;
	s_engine_player *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_engine_player *)data_iterator_next_inlined(&iterator)) != 0)
	{
		long team = player->team;

		if (team != NONE)
		{
			teams_with_player_records |= 1 << team;
			if (!(player->flags & k_player_has_left_flag))
			{
				playing_teams |= 1 << player->team;
			}
		}
	}
	if (playing_teams != old_playing_teams || teams_with_player_records != old_participating_teams)
	{
		dword added_teams = ~old_playing_teams & playing_teams;
		long team;

		globals->playing_teams = (word)playing_teams;
		globals->participating_teams |= teams_with_player_records;
		if (game_engine_get() && globals->globals_entity_index != NONE)
		{
			simulation_entity_mark_changed(globals->globals_entity_index, k_match_update_teams);
		}
		game_results_mark_active_teams();
		for (team = 0; team < k_variant_team_limit; team++)
		{
			if (added_teams & (1 << team))
			{
				set_result_counters(team, NONE, k_games_played_stat, 1);
			}
		}
	}
}

// Turns a local player's view black until the map's geometry is loaded and resets the respawn delay on the display.
// The user index must be valid even if no player is assigned to it. Only an assigned player has a respawn delay.
// @retail 0x1584c0
void game_engine_on_local_player_spawned(long user_index)
{
	long player_index = NONE;

	if (user_index != NONE)
	{
		player_index = g_local_player_assignments->players_by_user[user_index];
	}
	game_engine_multiplayer_state()->local_fades[user_index] = 1.0f;
	game_engine_multiplayer_state()->geometry_wait_flags |= 1 << user_index;
	if (player_index != NONE)
	{
		((s_engine_player *)g_player_records->data)[player_index & k_player_slot_mask].respawn_seconds = g_current_game->respawn_time;
	}
}

// Returns the player's own score for the current round, or 0 without a game engine.
// @retail 0x1587b0
long game_engine_get_individual_score(long player_index)
{
	long result = 0;
	s_statborg *statborg = game_engine_statborg_inline();

	if (statborg)
	{
		result = statborg->players[player_index & k_player_slot_mask].round_score;
	}
	return result;
}

// Returns the round score of a team that has taken part in the match, even if all its players have left.
// Returns -1 for any other team or without teams.
// @retail 0x1587f0
long statborg_get_team_score(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && game_engine_is_team_variant() && game_engine_team_has_participated(team))
	{
		result = game_engine_get_statborg()->teams[team].round_score;
	}
	return result;
}

// Writes the nonnegative round clock in seconds and whether it shows time left or time played.
// @retail 0x158850
void game_engine_get_clock_for_summary(long *clock_type, long *seconds)
{
	if (g_current_game->round_time_limit)
	{
		*clock_type = _session_clock_time_left;
		short round_time = game_engine_multiplayer_state()->round_time;
		*seconds = round_time > 0 ? round_time : 0;
	}
	else
	{
		*clock_type = _session_clock_time_played;
		short round_time = game_engine_multiplayer_state()->round_time;
		*seconds = round_time > 0 ? round_time : 0;
	}
}

#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

// Returns the player at this slot without checking whether the slot has been reused.
static inline s_engine_player *engine_player_get(long player_index)
{
	return (s_engine_player *)g_player_records->data + (player_index & k_player_slot_mask);
}

/* Tells whether a team has taken part in the match, even if all its players have left.
   This inline version of game_engine_team_has_participated keeps the test in its callers. */
static inline bool engine_team_has_participated(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < k_variant_team_limit)
	{
		result = (game_engine_multiplayer_state()->participating_teams & (1 << team)) != 0;
	}
	return result;
}

/* s_engine_player::handicap: how much of the usual shield and damage the player has. */
enum
{
	_handicap_full = 0,
	_handicap_three_quarters = 1,
	_handicap_half = 2,
	_handicap_quarter = 3
};

// Returns a player's maximum shield as a multiple of the usual one, after the shield option and the handicap.
// Any limit_type but k_player_shield_limit_selector gives 1.
// @retail 0x1588b0
real game_engine_get_maximum_shield(long player_index, long limit_type)
{
	player_index &= k_player_slot_mask;
	long index = player_index;
	s_engine_player *player = (s_engine_player *)g_player_records->data + index;
	real result = 1.0f;

	switch (limit_type)
	{
	case k_player_shield_limit_selector:
		// The juggernaut needs a separate option for triple shields.
		if (g_current_game->engine_index == _match_engine_juggernaut && juggernaut_is((short)player_index))
		{
			if (g_current_game->engine_flags & k_juggernaut_extra_shields)
			{
				result = 3.0f;
			}
			else
			{
				switch (engine_options()->shield_mode)
				{
				case _variant_normal_shields:
					result = 1.0f;
					break;
				case _variant_no_shields:
					result = 0.0f;
					break;
				case _variant_triple_shields:
					result = 1.0f;
					break;
				}
			}
		}
		else
		{
			switch (engine_options()->shield_mode)
			{
			case _variant_normal_shields:
				result = 1.0f;
				break;
			case _variant_no_shields:
				result = 0.0f;
				break;
			case _variant_triple_shields:
				result = 3.0f;
				break;
			}
		}
		// The handicap applies even to triple shields.
		switch (player->handicap)
		{
		case _handicap_full:
			result *= 1.0f;
			break;
		case _handicap_three_quarters:
			result *= 0.75f;
			break;
		case _handicap_half:
			result *= 0.5f;
			break;
		case _handicap_quarter:
			result *= 0.25f;
			break;
		}
		break;
	}
	return result;
}

/* Tells whether a base of the map was given to a team. */
static inline bool team_designator_is_assigned(long index)
{
	bool result = false;

	if (index >= 0 && index < s_game_engine_globals::k_team_designator_count)
	{
		result = (game_engine_multiplayer_state()->assigned_bases & (1 << index)) != 0;
	}
	return result;
}

// Returns the base (team designator) that a team was given, or NONE.
// @retail 0x158990
short game_engine_find_team_designator(long team)
{
	long i;

	for (i = 0; i < s_game_engine_globals::k_team_designator_count; i++)
	{
		if (team_designator_is_assigned(i) && game_engine_multiplayer_state()->team_designators[i] == team)
		{
			break;
		}
	}
	if (i == s_game_engine_globals::k_team_designator_count)
	{
		i = NONE;
	}
	return i;
}

// Returns true for a connected player who has not left, has a team and either has a unit or qualifies to
// return. Without a unit, a respawn hold or zero lives in a limited-lives game rules the player out. The
// countdown and spawn tick are separate checks. In individual games an assigned team is the player's
// slot. NONE still means no team.
// @retail 0x158a50
bool game_engine_player_is_in_play(long player_index)
{
	s_engine_player *player = engine_player_get(player_index);
	word flags = player->flags;
	bool result = false;

	if ((flags & k_player_connected_flag) && !(flags & k_player_has_left_flag) && player->team != NONE)
	{
		if (player->unit_index != NONE)
			result = true;
		else if (!(flags & k_player_respawn_hold_flag) && !player_is_out_of_lives(player_index))
			result = true;
	}
	return result;
}

// Counts participating teams or individual player slots, including slots held for players who left.
// @retail 0x158ab0
long game_engine_count_sides(void)
{
	long count = 0;

	if (game_engine_is_team_variant())
	{
		for (long team = 0; team < k_variant_team_limit; team++)
		{
			if (engine_team_has_participated(team))
			{
				count++;
			}
		}
	}
	else
	{
		s_record_pool_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while (data_iterator_next_inlined(&iterator))
		{
			count++;
		}
	}
	return count;
}

// Counts distinct team numbers from 0 through 15 among players who have not left, and how many of those
// teams are still in play. This skips NONE even in individual games.
// A remaining player keeps a team in play if game_engine_player_is_in_play returns true or the connected flag is clear.
// *last_player_index gets the last player who keeps a team in play and stays unchanged if there is none.
// Either count pointer may be null.
// @retail 0x158c00
void game_engine_count_teams_still_in_play(long *last_player_index, long *active_count, long *team_count)
{
	dword active_teams = 0;
	dword teams = 0;
	long teams_counted = 0;
	long active_counted = 0;
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_engine_player *player = (s_engine_player *)iterator.datum;
		long team = player->team;
		long datum_index = iterator.datum_index;

		if (!(player->flags & k_player_has_left_flag) && team >= 0 && team < k_team_mask_bits && team != NONE)
		{
			dword bit = 1 << team;

			if (!(teams & bit))
			{
				teams |= bit;
				teams_counted++;
			}
			if (game_engine_player_is_in_play(datum_index) || !(player->flags & (k_player_connected_flag | k_player_has_left_flag)))
			{
				*last_player_index = datum_index;
				if (!(active_teams & bit))
				{
					active_teams |= bit;
					active_counted++;
				}
			}
		}
	}
	if (team_count)
	{
		*team_count = teams_counted;
	}
	if (active_count)
	{
		*active_count = active_counted;
	}
}

// Notes whether the match starts with at least five, seven or nine players, for the rules that depend on its size.
// @retail 0x158e20
void game_engine_set_player_count_flags(void)
{
	s_engine_player_iterator iterator;
	long count = 0;

	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		count++;
	}
	if (count > 6)
	{
		game_engine_multiplayer_state()->flags |= k_at_least_seven_players;
	}
	if (count >= 5)
	{
		game_engine_multiplayer_state()->flags |= k_at_least_five_players;
	}
	if (count >= 9)
	{
		game_engine_multiplayer_state()->flags |= k_at_least_nine_players;
	}
}

// Tells whether anyone sits in one of the seats of a unit.
// @retail 0x158ff0
bool unit_has_seat_occupant(long unit_index)
{
	s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
	long seat_count = definition->unit.seats.count;
	long seat;

	for (seat = 0; seat < seat_count; seat++)
	{
		if (unit_seat_find_seated_child(unit_index, (short)seat) != NONE)
		{
			break;
		}
	}
	return seat != seat_count;
}

/* Returns the fraction of the local player's scoreboard that is open, from 0 to 1. Each whole tick
   adds four times its duration in seconds. */
static inline real local_scoreboard_open_fraction(long local_index)
{
	real fraction = (real)g_game_engine_local_state.scoreboard_open_ticks[local_index] * g_game_time_globals->seconds_per_tick * k_scoreboard_open_rate;

	return PIN(fraction, 0.0f, 1.0f);
}

// Returns true unless a multiplayer scoreboard fully covers the local player's HUD.
// Without an engine the scoreboard is ignored and the HUD stays visible.
// @retail 0x159170
bool game_engine_hud_is_visible(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (local_scoreboard_open_fraction(engine_player_get(player_index)->local_index) >= 1.0f)
		{
			result = false;
		}
	}
	return result;
}

// Returns HUD opacity, fading from 1 to 0 as the multiplayer scoreboard opens.
// Without an engine the HUD stays fully opaque.
// @retail 0x1591e0
real game_engine_get_hud_opacity(long local_index)
{
	real result = 1.0f;

	if (game_engine_get())
	{
		result = 1.0f - local_scoreboard_open_fraction(local_index);
	}
	return result;
}

// Returns true when the multiplayer view is fully black and has no player unit, so drawing can be skipped.
// A view with no local user counts as fully black.
// @retail 0x159610
bool game_engine_view_is_blacked_out(void)
{
	bool result = false;

	if (game_engine_get())
	{
		real fade_opacity = 1.0f;

		if (g_render_view_storage.view_context.local_user != NONE)
		{
			fade_opacity =
				game_engine_multiplayer_state()->local_fades[g_render_view_storage.view_context.local_user];
		}

		long local_user = g_render_view_storage.view_context.local_user;

		if (fade_opacity >= 1.0f)
		{
			long player_index = NONE;

			if (local_user != NONE)
			{
				player_index = g_local_player_assignments->players_by_user[local_user];
			}
			result = true;
			if (player_index != NONE && engine_player_get(player_index)->unit_index != NONE)
				result = false;
		}
	}
	return result;
}

// Returns true if the weapon's driver and gunner restrictions still apply to the carrier.
// Flag and bomb share an option. Oddball has its own.
// Other game types return false, so the weapon cannot bar those seats in multiplayer.
static inline bool game_engine_carrier_barred_from_vehicles()
{
	bool result = false;
	long mode = g_current_game->engine_index;

	if (mode == _match_engine_capture_the_flag || mode == _match_engine_assault)
	{
		result = !g_current_game->flag_and_bomb_rules.carrier_can_use_vehicles;
	}
	else if (mode == _match_engine_oddball)
	{
		result = !g_current_game->oddball_rules.carrier_can_use_vehicles;
	}
	return result;
}

// Tells whether the weapon's driver and gunner seat restrictions still apply to the carrier.
// @retail 0x159d40
bool game_engine_bars_carrier_from_vehicles(void)
{
	return game_engine_carrier_barred_from_vehicles();
}

// Returns true if the rules waive the weapon's seat restrictions for an objective carrier.
// @retail 0x159d80
bool game_engine_carrier_can_use_vehicles(void)
{
	return !game_engine_carrier_barred_from_vehicles();
}

// Tells whether the player is a juggernaut with unlimited reserve ammunition and no battery drain.
// @retail 0x159dd0
bool game_engine_player_has_infinite_ammunition(long player_index)
{
	bool result = false;

	if (game_engine_is_active() && g_current_game->engine_index == _match_engine_juggernaut && juggernaut_is((short)player_index) && (g_current_game->engine_flags & k_juggernaut_infinite_ammunition))
	{
		result = true;
	}
	return result;
}

// Tells whether a multiplayer game engine is selected, including between rounds.
// @retail 0x15dea0
bool game_engine_is_active(void)
{
	return game_engine_get() ? true : false;
}

// Asks for the state (e_match_round_state) that the round should change to, except on a distributed client.
// game_engine_update_round_transitions makes the change.
// @retail 0x15fe50
void game_engine_request_round_state(long round_state)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		game_engine_multiplayer_state()->requested_round_state = round_state;
	}
}

// Returns true if an active engine grants the player this bonus (e_player_bonus).
// @retail 0x15ff50
bool game_engine_player_has_bonus(long player_index, long bonus_type)
{
	bool result = false;
	c_game_engine_interface *engine = game_engine_get();

	if (engine)
	{
		result = engine->player_has_bonus(player_index, bonus_type);
	}
	return result;
}

// Returns true if the player has a motion sensor or no multiplayer engine is selected.
// Juggernauts have their own motion sensor option.
// @retail 0x15fef0
bool game_engine_player_has_motion_sensor(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (g_current_game->engine_index == _match_engine_juggernaut && juggernaut_is((short)player_index))
		{
			result = g_current_game->juggernaut_rules.motion_sensor;
		}
		else
		{
			result = g_current_game->variant_flags.motion_sensor_enabled;
		}
	}
	return result;
}

enum
{
	k_vehicle_reference_count = 12,

	/* Places in s_multiplayer_globals_data::individual_pickup_references. */
	_pickup_camouflage = 0,
	_pickup_shield = 1,

	/* String handles of model variants, for s_object_placement_data::model_variant_override. */
	k_five_way_variant = 0x5000694,
	k_two_way_variant = 0xb00078b,

	/* How many vehicles a random choice draws from. */
	k_five_way_choices = 5,
	k_two_way_choices = 2,
	k_four_way_choices = 4
};

/* What a map placement holds. Kinds 1 to 7 are vehicles. five_way, two_way, single and four_way tell how many
   vehicles the game options offer for the kind. first and second tell apart two kinds with the same choices. */
enum e_map_equipment_kind
{
	_map_equipment_weapon = 0,
	_map_equipment_five_way_first,
	_map_equipment_five_way_second,
	_map_equipment_two_way_first,
	_map_equipment_single_vehicle,
	_map_equipment_two_way_second,
	_map_equipment_four_way_first,
	_map_equipment_four_way_second,
	_map_equipment_powerup,
	_map_equipment_grenade
};

// Places in s_multiplayer_vehicle_references. The order in the tag differs from the menu order.
enum
{
	_vehicle_reference_five_way_base = 0,
	_vehicle_reference_five_way_third = 1,
	_vehicle_reference_two_way_first = 2,
	_vehicle_reference_two_way_second = 3,
	_vehicle_reference_single = 4,
	_vehicle_reference_five_way_fifth = 5,
	_vehicle_reference_five_way_fourth = 6,
	_vehicle_reference_four_way_first = 7,
	_vehicle_reference_four_way_third = 8,
	_vehicle_reference_four_way_second = 9,
	_vehicle_reference_four_way_fourth = 10
};

/* Multiplayer vehicle references indexed by the _vehicle_reference_* constants above. Five-way choices
   1 and 2 share one reference and select different model variants. */
struct s_multiplayer_vehicle_references
{
	s_tag_reference references[k_vehicle_reference_count];
};

/* Returns the runtime block of the multiplayer globals: the lists of weapons, items and vehicles of a match. */
static inline s_multiplayer_globals_data *multiplayer_globals_data()
{
	return ((s_multiplayer_globals *)g_tag_instances[
		g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->data;
}

/* Draws an option from 1 to range. */
static inline char random_option(short range)
{
	return (char)(random_index(&g_random_seeds->deterministic_seed, range) + 1);
}

/* Tracks weapon, item and vehicle placements and chooses the vehicle for each. choose picks one of the four vehicle
   selectors by the kind of the placement. The selectors return a tag index or NONE. Zero and
   unknown choices keep the map's tag and model variant, which can mean no vehicle. A specific choice
   sets *variant. Choosing no vehicle leaves *variant unchanged. Random selection retries missing tags
   forever if no choice has a tag. The entries array is the whole record, so the match's array of placements
   (s_game_engine_globals::netgame_entries) can be used as a c_engine_equipment. */
class c_engine_equipment
{
public:
	long choose_five_way_vehicle(long default_tag, char choice, long *variant);
	long choose_two_way_vehicle(long default_tag, char choice, long *variant);
	long choose_single_vehicle(long default_tag, char choice, long *variant);
	long choose_four_way_vehicle(long default_tag, char choice, long *variant);
	long choose(long default_tag, long *variant, char kind);
	void release_entry(long object_index, long index);

	s_netgame_entry_state entries[k_netgame_placement_count];
};

/* The vehicle options (s_current_game::vehicle_choices). There is one enumeration for each number of alternatives,
   and in all three zero is the map's default. */
enum
{
	_five_way_base = 1,
	_five_way_variant = 2,
	_five_way_third = 3,
	_five_way_fourth = 4,
	_five_way_fifth = 5,
	_five_way_random = 6,
	_five_way_none = 7
};

enum
{
	_two_way_first = 1,
	_two_way_second = 2,
	_two_way_random = 3,
	_two_way_none = 4
};

enum
{
	_four_way_first = 1,
	_four_way_second = 2,
	_four_way_third = 3,
	_four_way_fourth = 4,
	_four_way_random = 5,
	_four_way_none = 6
};

// Picks one of five vehicles, random, none or the map default. Serves the placement kinds
// _map_equipment_five_way_first and _map_equipment_five_way_second.
// @retail 0x15a140
long c_engine_equipment::choose_five_way_vehicle(long default_tag, char choice, long *variant)
{
	long result = default_tag;
	s_multiplayer_globals_data *settings = multiplayer_globals_data();

	switch (choice)
	{
	case _five_way_base:
		result = settings->vehicle_references->references[_vehicle_reference_five_way_base].tag_index;
		*variant = _string_id_none;
		break;
	case _five_way_variant:
		result = settings->vehicle_references->references[_vehicle_reference_five_way_base].tag_index;
		*variant = k_five_way_variant;
		break;
	case _five_way_third:
		result = settings->vehicle_references->references[_vehicle_reference_five_way_third].tag_index;
		*variant = _string_id_none;
		break;
	case _five_way_fourth:
		result = settings->vehicle_references->references[_vehicle_reference_five_way_fourth].tag_index;
		*variant = _string_id_none;
		break;
	case _five_way_fifth:
		result = settings->vehicle_references->references[_vehicle_reference_five_way_fifth].tag_index;
		*variant = _string_id_none;
		break;
	case _five_way_random:
		do
		{
			result = choose_five_way_vehicle(default_tag, random_option(k_five_way_choices), variant);
		}
		while (result == NONE);
		break;
	case _five_way_none:
		result = NONE;
		break;
	}
	return result;
}

// Picks one of two vehicles, random, none or the map default. Serves the placement kinds
// _map_equipment_two_way_first and _map_equipment_two_way_second.
// @retail 0x15a250
long c_engine_equipment::choose_two_way_vehicle(long default_tag, char choice, long *variant)
{
	long result = default_tag;
	s_multiplayer_globals_data *settings = multiplayer_globals_data();

	switch (choice)
	{
	case _two_way_first:
		result = settings->vehicle_references->references[_vehicle_reference_two_way_first].tag_index;
		*variant = k_two_way_variant;
		break;
	case _two_way_second:
		result = settings->vehicle_references->references[_vehicle_reference_two_way_second].tag_index;
		*variant = k_two_way_variant;
		break;
	case _two_way_random:
		do
		{
			result = choose_two_way_vehicle(default_tag, random_option(k_two_way_choices), variant);
		}
		while (result == NONE);
		break;
	case _two_way_none:
		result = NONE;
		break;
	}
	return result;
}

// Picks the vehicle for the placement kind _map_equipment_single_vehicle. Both choices use the same vehicle.
// Random loops forever if its tag is NONE.
// @retail 0x15a310
long c_engine_equipment::choose_single_vehicle(long default_tag, char choice, long *variant)
{
	long result = default_tag;
	s_multiplayer_globals_data *settings = multiplayer_globals_data();

	switch (choice)
	{
	case _two_way_first:
		result = settings->vehicle_references->references[_vehicle_reference_single].tag_index;
		*variant = _string_id_none;
		break;
	case _two_way_second:
		result = settings->vehicle_references->references[_vehicle_reference_single].tag_index;
		*variant = _string_id_none;
		break;
	case _two_way_random:
		do
		{
			result = choose_single_vehicle(default_tag, random_option(k_two_way_choices), variant);
		}
		while (result == NONE);
		break;
	case _two_way_none:
		result = NONE;
		break;
	}
	return result;
}

// Picks one of four vehicles, random, none or the map default. Serves the placement kinds
// _map_equipment_four_way_first and _map_equipment_four_way_second.
// @retail 0x15a3d0
long c_engine_equipment::choose_four_way_vehicle(long default_tag, char choice, long *variant)
{
	long result = default_tag;
	s_multiplayer_globals_data *settings = multiplayer_globals_data();

	switch (choice)
	{
	case _four_way_first:
		result = settings->vehicle_references->references[_vehicle_reference_four_way_first].tag_index;
		*variant = _string_id_none;
		break;
	case _four_way_second:
		result = settings->vehicle_references->references[_vehicle_reference_four_way_second].tag_index;
		*variant = _string_id_none;
		break;
	case _four_way_third:
		result = settings->vehicle_references->references[_vehicle_reference_four_way_third].tag_index;
		*variant = _string_id_none;
		break;
	case _four_way_fourth:
		result = settings->vehicle_references->references[_vehicle_reference_four_way_fourth].tag_index;
		*variant = _string_id_none;
		break;
	case _four_way_random:
		do
		{
			result = choose_four_way_vehicle(default_tag, random_option(k_four_way_choices), variant);
		}
		while (result == NONE);
		break;
	case _four_way_none:
		result = NONE;
		break;
	}
	return result;
}

enum
{
	/* s_scenario_netgame_equipment::flags */
	k_placement_start_at_rest = 1,
	k_placement_destroy_previous = 2,

	k_placement_game_type_count = 4,

	/* s_scenario_netgame_equipment::respawn_condition */
	_respawn_condition_after_pickup_or_move = 0,
	_respawn_condition_after_destruction = 1,

	/* s_current_game::weapon_respawn_rate and vehicle_respawn_rate. Zero keeps the usual time. */
	_respawn_rate_never = 1,
	_respawn_rate_half_time = 2,
	_respawn_rate_double_time = 3,

	k_one_placement_check_remaining = 1
};
#define k_default_respawn_seconds 30.0f
#define k_vehicle_abandonment_distance_squared 100.0f
#define k_item_moved_distance_squared 1.0f

// Chooses the vehicle of a placement by its kind, 1 to 7. No caller passes another kind.
// The selectors interpret each option byte as a signed choice.
// @retail 0x15a4d0
long c_engine_equipment::choose(long default_tag, long *variant, char kind)
{
	switch (kind)
	{
	case _map_equipment_five_way_first:
		return choose_five_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[0], variant);
	case _map_equipment_five_way_second:
		return choose_five_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[1], variant);
	case _map_equipment_two_way_first:
		return choose_two_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[2], variant);
	case _map_equipment_single_vehicle:
		return choose_single_vehicle(default_tag, (char)g_current_game->vehicle_choices[3], variant);
	case _map_equipment_two_way_second:
		return choose_two_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[4], variant);
	case _map_equipment_four_way_first:
		return choose_four_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[5], variant);
	case _map_equipment_four_way_second:
		return choose_four_way_vehicle(default_tag, (char)g_current_game->vehicle_choices[6], variant);
	default:
		__assume(0);
	}
}

// Returns the item tag or NONE if the options block it. The filter compares the tag index
// only with those of the two grenade pickups, camouflage and the shield pickup.
// Turning off shields also blocks the shield pickup.
// @retail 0x15a5b0
long game_engine_filter_item_by_options(long tag_index)
{
	s_multiplayer_globals_data *settings = multiplayer_globals_data();

	if (tag_index == settings->paired_pickups[0].tag_index && !TEST_FIELD_BIT(engine_options()->allow_grenade_pickups) ||
		tag_index == settings->paired_pickups[1].tag_index && !TEST_FIELD_BIT(engine_options()->allow_grenade_pickups) ||
		tag_index == settings->individual_pickup_references[_pickup_camouflage].tag_index && !TEST_FIELD_BIT(engine_options()->allow_camouflage_pickup) ||
		tag_index == settings->individual_pickup_references[_pickup_shield].tag_index && (!TEST_FIELD_BIT(engine_options()->allow_shield_pickup) || engine_options()->shield_mode == _variant_no_shields))
	{
		return NONE;
	}
	return tag_index;
}

/* An entry of g_object_headers. */
struct s_engine_object_header
{
	byte unknown00[8];
	s_engine_object *object;
};

// Returns the object in this pool slot. The caller supplies a live object index.
static inline s_engine_object *engine_object_get(long object_index)
{
	return ((s_engine_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
}

/* Marks selected object fields for comparison before sending updates. Only the distributed host marks
   an existing simulation entity it owns. */
static inline void engine_object_mark_dirty(long object_index, dword mask)
{
	s_engine_object *object = engine_object_get(object_index);

	if (object->simulation_index != NONE)
	{
		simulation_entity_mark_changed(object->simulation_index, mask);
	}
}

/* Finds an item in the list of objective items, or returns 0. */
static inline s_game_engine_object_entry *game_engine_object_entry(long object_index)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_game_engine_object_entry *result = 0;

	for (long i = 0; i < globals->objective_count; i++)
	{
		if (globals->objectives[i].object_index == object_index)
		{
			result = &globals->objectives[i];
		}
	}
	return result;
}

/* A map placement of an item or vehicle. tag_index is an item ('itmc') or vehicle ('vehc') collection, or NONE.
   kind is an e_map_equipment_kind. spawn_time and abandonment_seconds are in seconds, and zero means none given. */
struct s_scenario_netgame_equipment
{
	byte flags;
	byte unknown01[3];
	short game_types[k_placement_game_type_count];
	byte unknown0c[2];
	short spawn_time;
	short abandonment_seconds;
	short respawn_condition;
	union
	{
		char kind;
		signed char signed_kind;
	};
	byte unknown15[0x40 - 0x15];
	point3f position;
	vector3f rotation;
	union
	{
		dword group_tag;
		long signed_group_tag;
	};
	long tag_index;
	byte unknown60[0x90 - 0x60];
};
CHECK_SIZE(s_scenario_netgame_equipment, 0x90);
CHECK_OFFSET(s_scenario_netgame_equipment, game_types, 4);
CHECK_OFFSET(s_scenario_netgame_equipment, spawn_time, 0xe);
CHECK_OFFSET(s_scenario_netgame_equipment, abandonment_seconds, 0x10);
CHECK_OFFSET(s_scenario_netgame_equipment, respawn_condition, 0x12);
CHECK_OFFSET(s_scenario_netgame_equipment, kind, 0x14);
CHECK_OFFSET(s_scenario_netgame_equipment, position, 0x40);
CHECK_OFFSET(s_scenario_netgame_equipment, rotation, 0x4c);
CHECK_OFFSET(s_scenario_netgame_equipment, group_tag, 0x58);
CHECK_OFFSET(s_scenario_netgame_equipment, tag_index, 0x5c);

/* An item or vehicle collection starts with the count and pointer of s_weighted_choice_block
   in multiplayer_starting_weapons.cpp. The default spawn time follows. */
struct s_item_collection
{
	long choice_count;
	struct s_weighted_choice *choices;
	short spawn_time;
};
CHECK_OFFSET(s_item_collection, spawn_time, 8);

// Returns the base respawn time of a map item in seconds: its own time, that of its collection, or 30.
// @retail 0x15ac50
long game_engine_get_item_spawn_time(long index)
{
	s_scenario_netgame_equipment *equipment = &g_scenario->netgame_equipment[index];
	real seconds = k_default_respawn_seconds;
	if (equipment->spawn_time)
	{
		seconds = (real)equipment->spawn_time;
	}
	else if ((equipment->group_tag == _tag_code_item_collection || equipment->group_tag == _tag_code_vehicle_collection) && equipment->tag_index != NONE)
	{
		s_item_collection *collection = (s_item_collection *)g_tag_instances[equipment->tag_index & k_tag_index_mask].bytes;
		if (collection->spawn_time)
			seconds = (real)collection->spawn_time;
	}
	return real_to_long(seconds);
}

// Unlinks an object from the placement that created it. Distributed clients clear only the object's link.
// @retail 0x15b1e0
void c_engine_equipment::release_entry(long object_index, long index)
{
	s_engine_object *object = (((s_engine_object_header *)g_object_headers->data) + (object_index & k_object_pool_index_mask))->object;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		entries[index].index = NONE;
	}
	object->netgame_entry = NONE;
}

// Unlinks an object from its map item placement in the running game. Distributed clients clear only the object's link.
// Unlinking a map item reads its index through a volatile pointer to match the original's code.
// @retail 0x15b220
void game_engine_release_map_item(long object_index, long map_item_index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		game_engine_multiplayer_state()->netgame_entries[*(long const volatile *)&map_item_index].index = NONE;
	}
	object->netgame_entry = NONE;
}

// Adds delta within the counter's limits for the player and, if requested, the player's team. A team of
// NONE is skipped. Disabled or locked results ignore both changes.
// @retail 0x15b930
void game_results_add_player_counter(long player_index, bool by_team, long counter, long delta)
{
	long index = player_index & k_player_slot_mask;
	long const *counter_reference = &counter;
	long const *delta_reference = &delta;
	long team;

	if (by_team)
	{
		team = ((s_engine_player *)g_player_records->data)[index].team;
	}
	else
	{
		team = NONE;
	}
	game_results_add_statistic(index, team, *counter_reference, *delta_reference);
}

short g_game_engine_next_shot_id = 42;

// Logs a shot and returns its ID for later hit credit. Without a multiplayer engine or player it returns NONE.
// Reuses the first of eight slots free or over a minute old, otherwise the oldest.
// The 16-bit ID wraps through NONE, which also marks a free slot.
// Disabled or locked results skip the shot count but still allow logging.
// @retail 0x15cca0
short player_shot_log_add(long player_index, byte damage_type)
{
	short result = NONE;

	if (game_engine_get() && player_index != NONE)
	{
		long maximum_age = g_game_time_globals->ticks_per_second * k_shot_log_seconds;
		s_engine_player *player = engine_player_get(player_index);
		long slot = 0;
		long oldest_age = 0;
		long i;

		for (i = 0; i < s_player_datum::k_shot_log_capacity; i++)
		{
			s_player_shot *shot = &player->shot_log[i];
			long age = g_game_time_globals->game_time - shot->time;

			if (shot->identifier == NONE || age > maximum_age)
			{
				slot = i;
				break;
			}
			if (age > oldest_age)
			{
				slot = i;
				oldest_age = age;
			}
		}
		long time = g_game_time_globals->game_time;
		result = g_game_engine_next_shot_id++;
		player->shot_log[slot].identifier = result;
		player->shot_log[slot].damage_type = damage_type;
		player->shot_log[slot].time = time;
		game_results_add_category_statistic(player_index & k_player_slot_mask, _game_category_statistic_shots_fired,
			game_results_category_from_damage_type(damage_type), 1);
	}
	return result;
}

/* Returns true if a selected engine treats the teams as enemies. */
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

// Credits the shooter (player_index) with a hit for each logged shot with this identifier and takes the shot off the
// log, even when recording is off or locked. Only a target player of a hostile team counts, and an engine must be
// active. The target must be live. An identifier of NONE leaves the log unchanged.
// @retail 0x15cd90
void player_shot_log_credit_hit(long player_index, short shot_identifier, long target_player_index)
{
	s_engine_player *player = (s_engine_player *)datum_get_inlined(g_player_records, player_index);

	if (shot_identifier != NONE && player && game_engine_get())
	{
		if (game_engine_teams_are_hostile(engine_player_get(target_player_index)->team, player->team))
		{
			for (long i = 0; i < s_player_datum::k_shot_log_capacity; i++)
			{
				s_player_shot *shot = &player->shot_log[i];

				if (shot->identifier == shot_identifier)
				{
					game_results_add_category_statistic(player_index & k_player_slot_mask, _game_category_statistic_shots_hit,
						game_results_category_from_damage_type(shot->damage_type), 1);
					shot->identifier = NONE;
				}
			}
		}
	}
}

// Returns true in a limited-lives team game if no remaining teammate has a unit or a life left.
// A team with no remaining players also qualifies.
// @retail 0x15db80
bool game_engine_team_is_eliminated(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && g_current_game->lives_per_round > 0)
	{
		s_engine_player_iterator iterator;

		result = true;
		iterator.data = g_player_records;
		iterator.player_slot = NONE;
		iterator.player_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_engine_player *player = iterator.player;

			if (player->team == team && (player->unit_index != NONE || player->remaining_life_count != 0))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* Marks the player's match fields (k_player_update_*) for comparison before sending updates. This
   requires an engine and a simulation entity in the slot. Only the distributed host marks entities it
   owns. */
static inline void game_engine_player_mark_dirty(short player_slot, dword mask)
{
	if (game_engine_get())
	{
		long index = game_engine_multiplayer_state()->player_entity_indices[player_slot];

		if (index != NONE)
		{
			simulation_entity_mark_changed(index, mask);
		}
	}
}

// Reports a player's new index to the active engine and realigns unfinished results with the roster. The
// host checks each slot for updates if it has a locally owned entity.
// @retail 0x158000
void game_engine_on_player_index_changed(long previous_index, long player_index)
{
	c_game_engine_interface *engine = game_engine_get();

	if (engine)
	{
		long player_slot = player_index & k_player_slot_mask;

		engine->on_player_index_changed(previous_index, player_index);
		game_engine_player_mark_dirty((short)previous_index, k_all_player_updates);
		game_engine_player_mark_dirty((short)player_slot, k_all_player_updates);
		game_results_rearrange_players();
	}
}

// Keeps a player who was thrown out of a vehicle from entering one for two seconds, except on distributed clients.
// @retail 0x152140
void player_block_vehicle_entry(long player_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_engine_player *player = engine_player_get(player_index);
		player->flags |= k_player_vehicle_ban_flag;
		player->vehicle_entry_ban_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_vehicle_ban_seconds);
		game_engine_player_mark_dirty((short)player_index, k_player_update_vehicle_ban_flag);
	}
}

// Clears the respawn countdown and hides the death marker for each player still in the game.
// @retail 0x15dc40
void game_engine_reset_respawn_times(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player_slot = iterator.player_index & k_player_slot_mask;

		iterator.player->respawn_ticks = 0;
		game_engine_multiplayer_state()->players[player_slot].has_death_marker = 0;
		game_engine_player_mark_dirty((short)player_slot, k_player_update_death_marker_flag);
	}
}

// Records the player controlling the objective carrier, or NONE if nobody controls it.
// With an active engine the item must be registered. Only entries with a carrier are updated.
// @retail 0x15e300
void game_engine_update_objective_holder(long object_index)
{
	if (game_engine_get())
	{
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		if (entry->carrier_unit_index != NONE)
		{
			entry->carrier_player_index = engine_object_get(entry->carrier_unit_index)->player_index;
		}
	}
}

// Records the carrier of a registered objective and reports the pickup to the active engine. The carrier
// must be a live unit. Its controlling player may be NONE. Without an engine nothing changes.
// @retail 0x15e250
void game_engine_on_objective_picked_up(long object_index, long unit_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_engine_object *carrier = engine_object_get(unit_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		entry->carrier_unit_index = unit_index;
		entry->carrier_player_index = carrier->player_index;
		// Pickup sets has_carrier through the low byte. The drop below clears it through the word.
		object->weapon_status_flags |= k_objective_has_carrier;
		game_engine_get()->on_objective_picked_up(object_index, unit_index);
	}
}

// Clears the carrier and reports the drop. Supply a live, registered objective with the engine active.
// @retail 0x15e460
void game_engine_on_objective_dropped(long object_index, long unit_index)
{
	s_engine_object *object = engine_object_get(object_index);
	s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

	object->has_carrier = false;
	entry->carrier_unit_index = NONE;
	entry->carrier_player_index = NONE;
	game_engine_get()->on_objective_dropped(object_index, unit_index);
}

// Returns true if the options give the player shields, no engine is selected or player_index is NONE.
// The options can give shields to juggernauts alone.
// @retail 0x15eb20
bool game_engine_player_has_shields(long player_index)
{
	bool result = true;
	if (game_engine_get() && player_index != NONE)
	{
		if (g_current_game->engine_index == _match_engine_juggernaut)
		{
			if (juggernaut_is((short)player_index) && (g_current_game->engine_flags & k_juggernaut_extra_shields))
				result = true;
			else
				result = engine_options()->shield_mode != _variant_no_shields;
		}
		else
			result = engine_options()->shield_mode != _variant_no_shields;
	}
	return result;
}

// Returns the index of a tag in the list of weapons that the weapon set option can swap, or -1.
// @retail 0x15eb80
long game_engine_find_swappable_weapon(long tag_index)
{
	s_multiplayer_globals_data *settings = multiplayer_globals_data();
	long result = NONE;

	if (settings->weapon_count > 0)
	{
		for (long i = 0; i < settings->weapon_count; i++)
		{
			if (tag_index == settings->weapons[i].tag_index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Lets the game engine draw its objective markers in the world for the local player of the view.
// @retail 0x1595d0
void game_engine_render_world_for_player(void)
{
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];

		if (player_index != NONE)
		{
			c_game_engine_interface *engine = game_engine_get();

			if (engine)
			{
				engine->draw_objective_markers(player_index);
			}
		}
	}
}

// Lets the game engine draw its own marks on the local player's HUD.
// @retail 0x15ea50
void game_engine_render_hud_for_player(long user_index)
{
	c_game_engine_interface *engine = game_engine_get();

	if (engine && user_index != NONE)
	{
		engine->draw_player_hud(user_index);
	}
}

// Reports contact with an objective weapon or restarts an ordinary weapon's cleanup timer.
// Both actions require an active engine and a weapon.
// @retail 0x15e8e0
void game_engine_on_player_at_weapon(long object_index, long player_index)
{
	c_game_engine_interface *engine = game_engine_get();

	if (engine)
	{
		s_engine_object *object = engine_object_get(object_index);

		if ((1 << object->type) & k_object_weapon_flag)
		{
			if (((s_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->objective_type)
			{
				engine->on_player_at_objective(player_index, object_index);
			}
			else
			{
				object->cleanup_start_time = g_game_time_globals->game_time;
			}
		}
	}
}

// Registers an objective if an engine is active and one of the eight slots is free.
// Successful registration also reports a pickup if a unit already holds the item.
// @retail 0x15e050
void game_engine_register_objective(long object_index, short objective_slot)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();

	if (g_game_engine_table[globals->engine_index])
	{
		s_engine_object *object = engine_object_get(object_index);
		long count = globals->objective_count;

		if (count < sizeof(globals->objectives) / sizeof(globals->objectives[0]))
		{
			s_game_engine_object_entry *entry;

			globals->objective_count = count + 1;
			object->is_objective = true;
			entry = &globals->objectives[count];
			object->objective_slot = objective_slot;
			engine_object_mark_dirty(object_index, k_weapon_objective_slot_flag);
			entry->objective_slot = objective_slot;
			entry->object_index = object_index;
			entry->carrier_unit_index = NONE;
			entry->carrier_player_index = NONE;
			g_game_engine_table[globals->engine_index]->on_objective_registered(object_index);
			if (object->unit_index != NONE)
			{
				game_engine_on_objective_picked_up(object_index, object->unit_index);
			}
		}
	}
}

// Removes an objective from the list, first reporting a drop if it has a recorded carrier.
// Without an engine nothing changes. With one, the caller must supply a registered item.
// @retail 0x15e130
void game_engine_unregister_objective(long object_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);
		long index;

		if (entry->carrier_unit_index != NONE)
		{
			game_engine_on_objective_dropped(object_index, object->unit_index);
		}
		game_engine_get()->on_objective_removed(object_index);
		object->is_objective = false;
		object->objective_slot = NONE;
		engine_object_mark_dirty(object_index, k_weapon_objective_slot_flag);
		index = entry - game_engine_multiplayer_state()->objectives;
		if (index < game_engine_multiplayer_state()->objective_count - 1)
		{
			game_engine_multiplayer_state()->objectives[index] =
				game_engine_multiplayer_state()->objectives[game_engine_multiplayer_state()->objective_count - 1];
		}
		game_engine_multiplayer_state()->objective_count--;
	}
}

// Takes every objective item off the list and requests its deletion. Copies the list first, since each removal can
// move the last item into the gap.
// @retail 0x15e4d0
void game_engine_delete_all_objectives(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	long objects[k_objective_item_limit];
	long count = 0;
	long i;

	for (i = 0; i < globals->objective_count; i++)
	{
		objects[count++] = globals->objectives[i].object_index;
	}
	for (i = 0; i < count; i++)
	{
		long object_index = objects[i];

		game_engine_unregister_objective(object_index);
		object_request_deletion(object_index);
	}
}

// Unregisters a weapon being deleted if the weapon is marked as an objective.
// @retail 0x15e7a0
void __stdcall game_engine_on_object_deleted(long object_index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (((1 << object->type) & k_object_weapon_flag) && TEST_FIELD_BIT(object->is_objective))
	{
		game_engine_unregister_objective(object_index);
	}
}

/* Tells every object which object is being deleted. This is the first callback in the table below.
   Each callback receives the index of the object being deleted. */
void __stdcall objects_notify_object_removed(long object_index);

void (__stdcall *g_object_deletion_callback_table[])(long object_index) =
{
	objects_notify_object_removed,
	lights_on_object_deleted,
	ai_on_object_deleted,
	players_on_object_deleted,
	first_person_weapons_on_object_deleted,
	game_engine_on_object_deleted,
	hs_on_object_deleted,
	effects_on_object_deleted,
};

// Has the players' connection statistics compared and sent every three seconds, except on a distributed client.
// It goes through all player slots. With an active engine, the distributed host marks the statistics on each
// entity it owns.
// @retail 0x15ece0
void game_engine_refresh_connection_statistics(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_game_time_globals *time = g_game_time_globals;
		s_game_engine_globals *globals = game_engine_multiplayer_state();

		if (time->game_time >= globals->last_connection_update_tick + time->ticks_per_second * k_connection_update_seconds)
		{
			for (long i = 0; i < k_variant_player_limit; i++)
			{
				game_engine_player_mark_dirty((short)i, k_player_update_connection_statistics_flag);
			}
			globals->last_connection_update_tick = time->game_time;
		}
	}
}

// Tells whether a player, or the team of the player, is in the lead and whether the lead is shared.
// @retail 0x159460
void game_engine_get_player_standing(long player_index, bool *leading, bool *tied)
{
	long player_slot = player_index & k_player_slot_mask;
	s_engine_player *player = (s_engine_player *)g_player_records->data + player_slot;
	bool is_tied = false;
	bool is_leading = true;

	// A team's score still counts after its last player leaves.
	if (game_engine_is_team_variant())
	{
		long score = statborg_get_team_score(player->team);

		for (long team = 0; team < k_variant_team_limit; team++)
		{
			if (team != player->team && game_engine_team_has_participated(team))
			{
				long difference = statborg_get_team_score(team) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				else if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	else
	{
		// In individual games, players who left no longer compete.
		long score = game_engine_get_individual_score(player_index);
		s_engine_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.player_slot = NONE;
		iterator.player_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player_index != player_index)
			{
				long difference = game_engine_get_individual_score(iterator.player_index) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	// Equal scores below first place never count as a tie.
	if (is_leading)
	{
		*leading = true;
		*tied = is_tied;
	}
	else
	{
		*leading = false;
		*tied = false;
	}
}

// Links vehicles and items to map placements. The last object visited wins each placement.
// Only distributed clients keep unclaimed entries. The cursor and the object share one record to match the original's
// stack layout.
// @retail 0x15adb0
void game_engine_rebind_map_items(s_netgame_entry_state *entries)
{
	struct
	{
		s_engine_object *object;
		s_object_table_cursor iterator;
	} local;
	s_loaded_scenario *scenario = g_scenario;

	game_engine_clear_map_item_entries(entries);
	object_iterator_new(&local.iterator, (k_object_item_mask | k_object_vehicle_flag), 0);
	while ((local.object = (s_engine_object *)object_advance_walk(&local.iterator)) != 0)
	{
		long index = local.object->netgame_entry;

		if (index >= 0 && index < scenario->netgame_equipment_count)
		{
			if (entries[index].index != NONE)
			{
				((c_engine_equipment *)entries)->release_entry(entries[index].index, index);
			}
			entries[index].respawn_time = 0;
			entries[index].index = local.iterator.object_index;
		}
		else
		{
			local.object->netgame_entry = NONE;
		}
	}
}

// Returns the damage factor between players: handicap, bonuses, spawn protection and friendly fire.
// @retail 0x15dec0
real game_engine_damage_scale_between_players(long attacker_index, long victim_index)
{
	real result = 1.0f;

	if (game_engine_get() && attacker_index != victim_index)
	{
		result = 1.0f;

		if (attacker_index != NONE)
		{
			switch (engine_player_get(attacker_index)->handicap)
			{
			case _handicap_full:
				result *= 1.0f;
				break;
			case _handicap_three_quarters:
				result *= 0.75f;
				break;
			case _handicap_half:
				result *= 0.5f;
				break;
			case _handicap_quarter:
				result *= 0.25f;
				break;
			}
			if (victim_index != NONE)
			{
				if (game_engine_player_has_bonus(attacker_index, _player_bonus_extra_damage))
				{
					result *= k_bonus_damage_multiplier;
				}
				if (game_engine_player_has_bonus(victim_index, _player_bonus_damage_resistance))
				{
					result *= 0.5f;
				}
				if (engine_player_get(victim_index)->spawn_protection_ticks > 0)
				{
					result *= k_spawn_protection_damage_scale;
				}
				if (!TEST_FIELD_BIT(engine_options()->friendly_fire) && !game_engine_is_opposing_team(engine_player_get(attacker_index)->team, engine_player_get(victim_index)->team))
				{
					result = 0.0f;
				}
			}
		}
	}
	return result;
}

// Sets the player's respawn timer to the shortest positive friendly countdown of at least minimum ticks,
// including the player's own. Uses maximum ticks if none is shorter.
// The engine decides hostility. In Juggernaut even different teams can be friendly.
// Players can still spawn on different ticks because game_engine_update_player_respawn checks their slots.
// @retail 0x15d6c0
void player_join_team_respawn(long player_index, long maximum, long minimum)
{
	s_engine_player *player = engine_player_get(player_index);
	s_engine_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_engine_player *other = iterator.player;

		if (other->respawn_ticks > 0 &&
			!game_engine_get()->teams_are_hostile(other->team, player->team) &&
			other->respawn_ticks >= minimum && other->respawn_ticks < maximum)
		{
			maximum = other->respawn_ticks;
		}
	}
	player->respawn_ticks = maximum;
}

/* Entries in a placement's list of game types that stand for several types at once. */
enum
{
	k_all_game_types = 12,
	k_except_flag_and_bomb = 13,
	k_except_flag_and_bomb_alternate = 14
};

// Returns the index of the first entry in types matching the engine's reported type, or NONE.
// Flag and bomb share placements.
// King of the Hill reports inactive. Without an engine only an explicit inactive entry matches.
// @retail 0x15a090
long game_engine_type_list_find(long type, long count, short const *types)
{
	long const *count_reference = &count;
	long result = NONE;
	long i;

	if (game_engine_get())
	{
		for (i = 0; i < *count_reference; i++)
		{
			short entry = types[i];
			bool match = entry == type;

			if ((type == _match_engine_assault || type == _match_engine_capture_the_flag) && (entry == _match_engine_assault || entry == _match_engine_capture_the_flag))
			{
				match = true;
			}
			if (entry == k_all_game_types)
			{
				match |= true;
			}
			else if (entry == k_except_flag_and_bomb)
			{
				match |= type != _match_engine_capture_the_flag && type != _match_engine_assault;
			}
			else if (entry == k_except_flag_and_bomb_alternate)
			{
				match |= type != _match_engine_capture_the_flag && type != _match_engine_assault;
			}
			if (match)
			{
				result = i;
				break;
			}
		}
	}
	else
	{
		for (i = 0; i < *count_reference; i++)
		{
			if (types[i] == _match_engine_inactive)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Requests deletion of linked objects and lets matching placements try to spawn at the next check.
// Runs at round index zero and on full resets, except on distributed clients.
// @retail 0x15ad30
void game_engine_restart_map_items(s_netgame_entry_state *entries)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_loaded_scenario *scenario = g_scenario;

		if (TEST_FIELD_BIT(engine_options()->reset_map_each_round) || game_engine_multiplayer_state()->current_round_index == 0)
		{
			for (short i = 0; i < scenario->netgame_equipment_count; i++)
			{
				if (entries[i].index != NONE)
				{
					object_request_deletion(entries[i].index);
					entries[i].index = NONE;
				}
				entries[i].respawn_time = k_one_placement_check_remaining;
				entries[i].abandoned_time = 0;
			}
		}
	}
}

void __stdcall game_engine_add_team_score(long team, long delta);

/* Adds to a score and keeps it between -k_statistic_limit and k_statistic_limit. */
static __forceinline void add_clamped_score(short *score, short delta)
{
	*score = (short)PIN(*score + delta, -k_statistic_limit, k_statistic_limit);
}

/* Returns true when the current multiplayer game uses teams.
   This is the same test as game_engine_is_team_variant, written this way to match the original's code. */
static __forceinline bool score_teams_enabled()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
	}
	return result;
}

// Applies a change to the player's round score and returns true if accepted, even at the score limit.
// Requires an engine and an active round. Outside distributed client mode the requested state
// must also be active. Rejects NONE but assumes any other index is live. Scores stay between -30000 and 30000.
// The team uses its own scoring rule. Reaching the score to win can end the round.
// @retail 0x15b7c0
bool game_engine_add_player_score(long delta, long player_index)
{
	bool result = false;
	s_game_engine_globals *globals = game_engine_multiplayer_state();

	if (game_engine_get() && globals->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			globals->requested_round_state == _match_round_active) && player_index != NONE)
	{
		long index = player_index & k_player_slot_mask;
		s_engine_player *player = &((s_engine_player *)g_player_records->data)[index];
		add_clamped_score(&globals->statborg.players[index].round_score, (short)delta);
		if (game_engine_get() && globals->statborg_entity_index != NONE)
		{
			simulation_entity_mark_changed(globals->statborg_entity_index, 1 << index);
		}
		result = true;
		if (score_teams_enabled() && player->team != NONE)
		{
			game_engine_add_team_score(player->team, delta);
		}
		else if (!score_teams_enabled() && delta > 0 && g_current_game->score_to_win &&
			globals->statborg.players[player_index & k_player_slot_mask].round_score >= g_current_game->score_to_win)
		{
				// Credit the win and let the round and win limits decide whether the game ends.
				game_engine_win_round(player_index, 0);
		}
		game_engine_multiplayer_state()->flags |= k_scores_changed;
	}
	return result;
}

/* The unit's camouflage flags and fade. This view names the individual bits of
   s_unit_record::state_flags. */
struct s_engine_unit_effect
{
	byte unknown00[0x134];
	union
	{
		dword state_flags;
		struct
		{
			dword : 3;
			dword has_active_camouflage : 1;
			dword is_extended_camouflage_active : 1;
			dword : 27;
		};
	};
	byte unknown138[0x2b0 - 0x138];
	real camouflage_strength;
	real extended_camouflage_fade;
	real camouflage_fade_rate;
};

/* Returns the object at the given index.
   This is the same lookup as engine_object_get, with the index in a local to match the original's code. */
static __forceinline s_engine_object *effect_object_get(long object_index)
{
	s_engine_object_header *headers = (s_engine_object_header *)g_object_headers->data;
	long index = object_index & k_object_pool_index_mask;
	return (headers + index)->object;
}

// Turns on active camouflage for the player's unit when the powerup starts. Other powerups need no change here.
// @retail 0x152240
void player_powerup_effect_begin(long player_index, short effect)
{
	short const *effect_reference = &effect;

	if (*effect_reference == s_player_datum::k_active_camouflage_effect)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->has_active_camouflage = true;
		unit->camouflage_fade_rate = k_camouflage_fade_rate;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			simulation_entity_mark_changed(object->simulation_index, k_unit_update_camouflage);
		}
	}
}

// Sets the unit's active and extended camouflage flags again and restores its fade rate.
// The caller then extends the timer.
// @retail 0x1522b0
void player_extend_timed_effect(long player_index, short effect)
{
	if (effect == s_player_datum::k_active_camouflage_effect)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);
		/* The unit is looked up again for the extended camouflage flag to match the original's code. */
		s_engine_unit_effect *same_unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->has_active_camouflage = true;
		same_unit->is_extended_camouflage_active = true;
		unit->camouflage_fade_rate = k_camouflage_fade_rate;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			simulation_entity_mark_changed(object->simulation_index, k_unit_update_camouflage);
		}
	}
}

// Caps active camouflage on the player's unit at half strength. Flag, bomb and ball carriers with the
// camouflage bonus are exempted by the callers.
// @retail 0x15fe70
void player_weaken_camouflage(long player_index)
{
	if (player_index != NONE)
	{
		s_engine_player *player = engine_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_engine_unit_effect *unit = (s_engine_unit_effect *)engine_object_get(player->unit_index);

			if (TEST_FIELD_BIT(unit->has_active_camouflage))
			{
				unit->camouflage_strength = unit->camouflage_strength > k_camouflage_strength_cap ? k_camouflage_strength_cap : unit->camouflage_strength;
				simulation_object_mark_changed(player->unit_index, k_unit_update_camouflage);
			}
		}
	}
}

// Starts the countdown to the end of the game unless it has already started or this is a distributed client.
// @retail 0x15ba00
void game_engine_finish_game(void)
{
	if (!g_current_game->finish_countdown_started && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		game_finish_countdown_start();
	}
}

// Writes a score as a time in games that count seconds and as a number in other games.
// This declaration keeps the call out of line in the original build.
__declspec(noinline) void game_engine_score_to_text(long score, word *text);

// Writes a score as text: as a time in the games that count seconds, else as a number.
// @retail 0x159130
void game_engine_score_to_text(long score, word *text)
{
	switch (g_current_game->engine_index)
	{
	case _match_engine_oddball:
	case _match_engine_king_of_the_hill:
	case _match_engine_territories:
		game_engine_format_time(score, text);
		break;
	default:
		unicode_string_format(text, (word const *)L"%d", score);
		break;
	}
}

// Makes a script list of registered objective items and returns its index, or NONE if allocation fails.
// The list is empty without an engine. If an item reference cannot be allocated, the count still
// increases but the item is missing.
// @retail 0x15e730
long game_engine_get_objective_list(void)
{
	long list_index = object_list_create();

	if (list_index != NONE)
	{
		s_game_engine_globals *globals = game_engine_multiplayer_state();

		if (game_engine_get())
		{
			for (long i = 0; i < globals->objective_count; i++)
			{
				object_list_prepend(list_index, globals->objectives[i].object_index);
			}
		}
	}
	return list_index;
}

// Requests the end of the round. Announces it unless skip_event is set or the whole game is ending. Distributed
// clients do nothing.
// @retail 0x15b980
void game_engine_request_round_end(bool skip_event)
{
	bool const *skip_reference = &skip_event;
	s_event event;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		game_engine_multiplayer_state()->requested_round_state = _match_round_ended;
		if (g_current_game->simulation_mode != _simulation_distributed_client && !g_current_game->finish_countdown_started && !*skip_reference)
		{
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_round_end);
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
	}
}

// Updates the team's round score. The team either adds delta or takes its lowest or highest player score.
// Only increases count in the latter two modes. An increase to or past a nonzero score to win
// credits the team with a win. This test uses the calculated score before the stored score is limited.
// Except on distributed clients, a win requests the end of the round.
// @retail 0x15b650
void __stdcall game_engine_add_team_score(long team, long delta)
{
	s_statborg *statistics = game_engine_statborg_inline();
	long mode = g_current_game->team_scoring;
	long old_score = statistics->teams[team].round_score;
	long score = (long)k_empty_team_score;
	if (mode == _variant_add_team_points)
		score = old_score + delta;
	else
	{
		// Find the lowest or highest score among remaining teammates, including those out of lives.
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.player_slot = NONE;
		iterator.player_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team)
			{
				long current = statistics->players[iterator.player_index & k_player_slot_mask].round_score;
				if (score == (long)k_empty_team_score)
					score = current;
				else
				{
					switch (g_current_game->team_scoring)
					{
					case _team_score_lowest:
						if (score > current)
							score = current;
						break;
					case _team_score_highest:
						if (score <= current)
							score = current;
						break;
					}
				}
			}
		}
		// A drop in individual scores cannot cost the team points.
		if (score <= old_score)
			return;
	}
	// Pass the uncapped score change to the flag, ball or bomb results counter.
	// The results recorder applies its own limits and ignores changes while disabled or locked.
	if (score != old_score)
	{
		game_engine_add_team_statistic(team, statistics, k_round_score_field, NONE, score - old_score);
		switch (g_current_game->engine_index)
		{
		case _match_engine_capture_the_flag:
			game_results_add_statistic(NONE, team, k_flag_points_stat, score - old_score);
			break;
		case _match_engine_oddball:
			game_results_add_statistic(NONE, team, k_ball_points_stat, score - old_score);
			break;
		case _match_engine_assault:
			game_results_add_statistic(NONE, team, k_assault_points_stat, score - old_score);
			break;
		}
	}
	if (score > old_score && g_current_game->score_to_win && score >= g_current_game->score_to_win)
		game_engine_win_round(team, false);
}

/* Sets a player's results counter within its limits. Pass the slot, not the full index.
   Ignores NONE and disabled or locked results. */
static __forceinline void game_results_set_player_counter(long player_slot, long statistic, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[statistic].minimum;
		long maximum = g_game_results_statistic_table[statistic].maximum;
		if (player_slot != NONE)
		{
			s_game_results_counter *counter = &g_game_results.counters.player_counters[player_slot][statistic];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Ends a round: credits the winning team or individual on every machine. An individual needs a valid player record.
// NONE means a draw. Except on distributed clients, requests the round end and starts the finish
// countdown if finish_game is set, a round or win limit is reached or round 32 ends.
// @retail 0x15b3a0
void game_engine_win_round(long player_or_team, bool finish_game)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	long wins = 0;

	// A team win also counts for each player on the winning team who has not left.
	if (player_or_team != NONE)
	{
		if (game_engine_is_team_variant())
		{
			game_engine_add_team_statistic(player_or_team, &globals->statborg, k_rounds_won_field, k_rounds_won_counter, 1);
			s_engine_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.player_slot = NONE;
			iterator.player_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.player->team == player_or_team)
				{
					s_statborg *statistics = game_engine_statborg_inline();
					long index = iterator.player_index & k_player_slot_mask;
					short *player_rounds_won = &statistics->players[index].rounds_won;

					add_clamped_score(player_rounds_won, 1);
					if (game_engine_get() && globals->statborg_entity_index != NONE)
					{
						simulation_entity_mark_changed(globals->statborg_entity_index, 1 << index);
					}
					game_results_set_player_counter(index, k_rounds_won_counter, *player_rounds_won);
				}
			}
			wins = game_engine_statborg_inline()->teams[player_or_team].rounds_won;
		}
		else if (record_pool_lookup(g_player_records, player_or_team))
		{
			game_engine_add_player_statistic(player_or_team, k_rounds_won_counter, game_engine_get_statborg(), k_rounds_won_field, 1, false);
			wins = game_engine_get_statborg()->players[player_or_team & k_player_slot_mask].rounds_won;
		}
	}

	// Fixed limits count rounds played. First-to limits count only wins.
	long limit_kind = g_current_game->round_limit;
	if ((limit_kind == _variant_single_round && (short)globals->current_round_index >= 0) ||
		(limit_kind == _play_two_rounds && (short)globals->current_round_index >= 1) ||
		(limit_kind == _play_four_rounds && (short)globals->current_round_index >= 3) ||
		(limit_kind == _play_six_rounds && (short)globals->current_round_index >= 5) ||
		(limit_kind == _first_to_two_rounds && player_or_team != NONE && wins >= 2) ||
		(limit_kind == _first_to_three_rounds && player_or_team != NONE && wins >= 3) ||
		(limit_kind == _first_to_four_rounds && player_or_team != NONE && wins >= 4))
	{
		finish_game = true;
	}
	bool finished = (short)globals->current_round_index >= k_last_round_index || finish_game;
	if (finished)
	{
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			globals->requested_round_state = _match_round_ended;
		}
		if (!g_current_game->finish_countdown_started && g_current_game->simulation_mode != _simulation_distributed_client)
		{
			game_finish_countdown_start();
		}
	}
	else
	{
		game_engine_request_round_end(false);
	}
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

// Writes the round clock in minutes and seconds if code is the clock character. Negative time shows as zero.
// Any other code gives an error message. maximum_count counts wide characters.
// @retail 0x15ea80
void game_engine_get_clock_text(long code, word *buffer, long maximum_count)
{
	word text[k_engine_text_capacity];

	if (code != _text_token_round_time_left)
	{
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"invalid game engine character");
	}
	else
	{
		short round_seconds = game_engine_multiplayer_state()->round_time;
		long seconds = 0;

		text[0] = 0;
		if (round_seconds > 0)
		{
			seconds = round_seconds;
		}
		game_engine_format_time(seconds, text);
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"%s", text);
	}
}

// Returns the squared distance between two points in the world.
static __forceinline real engine_distance_squared(point3f const *first, point3f const *second)
{
	real x = first->x - second->x;
	real y = first->y - second->y;
	real z = first->z - second->z;
	real result = z * z;
	result += x * x;
	result += y * y;
	return result;
}

// Returns true if any player unit's bounds center lies strictly inside the radius.
// Units of players who have left still count.
// @retail 0x15f060
bool players_any_near_point(point3f const *position, real radius)
{
	s_engine_player_iterator iterator;

	radius *= radius;
	bool result = false;
	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		s_engine_object *object = engine_object_get(iterator.player->unit_index);

		result = engine_distance_squared(position, &object->bounds_center) < radius;
		if (result)
		{
			break;
		}
	}
	return result;
}

// Adds round scores to player and team totals and resets kill streaks, chains and last kill times.
// Clears round scores unless the finish countdown has started.
// Without a score table only the flag for changed scores is set.
// @retail 0x15dd10
void game_engine_bank_round_scores(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	s_statborg *statistics = game_engine_statborg_inline();
	if (statistics)
		game_engine_accumulate_round_scores(statistics);
	globals->flags |= k_scores_changed;
}

// Keeps at least half a second of active camouflage on the unit while the player has the bonus.
// Losing the bonus leaves the remaining time intact.
// @retail 0x15b270
void game_engine_update_player_camouflage(long player_index)
{
	c_game_engine_interface *engine = game_engine_get();
	if (engine && engine->player_has_bonus(player_index, _player_bonus_camouflage) && engine_player_get(player_index)->unit_index != NONE)
	{
		player_powerup_ensure_time(player_index, s_player_datum::k_active_camouflage_effect, (short)real_to_long(g_game_time_globals->ticks_per_second * k_camouflage_renewal_seconds));
	}
}

// Counts a second of team time alive if any remaining teammate has a unit.
// Checks at whole seconds of active play except on distributed clients.
// Disabled or locked results ignore the increment.
// @retail 0x15ba90
void game_engine_count_team_time_alive(long team)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client && game_engine_is_round_active() && g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.player_slot = NONE;
		iterator.player_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team && iterator.player->unit_index != NONE)
			{
				game_results_add_statistic(NONE, team, _game_statistic_seconds_alive, 1);
				break;
			}
		}
	}
}

// Requests an unscored kill before a team change in a team game, except on distributed clients.
// If the player still has a unit, detaches it and sets a two-second respawn timer.
// @retail 0x158090
void game_engine_kill_player_changing_team(long player_index, short new_team)
{
	long const *player_reference = &player_index;
	short const *team_reference = &new_team;
	if (game_engine_is_team_variant() && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_engine_player *player = engine_player_get(*player_reference);
		if (*team_reference != player->team && player->unit_index != NONE)
		{
			damage_apply_default_kill(player->unit_index, 0, false, true, true);
			if (player->unit_index != NONE)
			{
				player_set_unit(*player_reference, NONE);
				player->respawn_ticks = k_team_change_respawn_seconds * g_game_time_globals->ticks_per_second;
			}
		}
	}
}

// Reports the departure to the engine and local players and updates the results roster.
// Except on distributed clients, also updates team membership in team games.
// @retail 0x157de0
void game_engine_on_player_left(long player_index)
{
	if (game_engine_get())
	{
		if (g_current_game->simulation_mode != _simulation_distributed_client && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->on_player_left(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_left);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_dispatch(&event);
		}
		game_results_rearrange_players();
		game_engine_player_mark_dirty((short)player_index, k_player_update_connected_flag);
	}
}

// Tells the engine about a team change in a team game. The caller must set the new team first.
// Except on distributed clients, clears the player's round score, updates team membership
// and announces the change after game tick 1.
// @retail 0x1582d0
void game_engine_on_player_team_changed(long player_index, short new_team)
{
	short const *new_team_reference = &new_team;
	if (game_engine_is_team_variant())
	{
		s_statborg *statistics = game_engine_statborg_inline();
		if (g_current_game->simulation_mode != _simulation_distributed_client)
			game_engine_clear_player_statistic(player_index, k_round_score_field, (s_statborg_columns *)statistics);
		game_engine_get()->on_player_team_changed(player_index);
		if (g_current_game->simulation_mode != _simulation_distributed_client)
			game_engine_update_teams_with_players();
		if (g_game_time_globals->game_time > k_silent_team_change_through_tick)
		{
			s_engine_player *player = engine_player_get(player_index);
			// As in the original, the caller passes the new team, so both fields can name it.
			long effect_team = *new_team_reference;
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_changed_team);
			event.cause_player_index = player_index;
			event.cause_team = player->team;
			event.effect_team = effect_team;
			game_engine_event_send_inline(&event);
		}
	}
}

// Adjusts the player's shield when the handicap changes, except on distributed clients.
// The player needs a unit and the match needs an active engine.
// A lower handicap delays recharge by one tick if no delay remains. A higher one caps the shield at the new maximum.
// The common object record names the shield fields omitted from engine_object_get's item view.
// @retail 0x1583d0
void game_engine_on_player_handicap_changed(short old_handicap, short new_handicap, long player_index)
{
	if (game_engine_get() && g_current_game->simulation_mode != _simulation_distributed_client && old_handicap != new_handicap)
	{
		if (old_handicap > new_handicap)
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_object_common_datum *object = (s_object_common_datum *)engine_object_get(player->unit_index);
				if (object->shield_stun_ticks == 0)
					object->shield_stun_ticks = 1;
			}
		}
		else
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_object_common_datum *object = (s_object_common_datum *)engine_object_get(player->unit_index);
				real maximum = game_engine_get_maximum_shield(player_index, k_player_shield_limit_selector);
				if (object->shield_vitality >= maximum)
				{
					object->shield_vitality = maximum;
					simulation_object_mark_changed(player->unit_index, k_object_shield_vitality_flag);
				}
			}
		}
	}
}

// Announces boarding and requests a medal only for seats marked for boarding.
// The unit needs a controlling player in multiplayer outside distributed client mode.
// Disabled or locked results ignore the medal.
// @retail 0x15e7f0
void game_engine_on_vehicle_boarded(long unit_index, long vehicle_index)
{
	s_unit_record *unit = (s_unit_record *)engine_object_get(unit_index);
	if (g_current_game->game_mode == _game_mode_multiplayer && g_current_game->simulation_mode != _simulation_distributed_client && unit->controlling_player != NONE && unit->parent_seat_index != NONE)
	{
		long definition_index = engine_object_get(vehicle_index)->definition_index;
		s_unit_definition *definition = (s_unit_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		// The seats tag block stores its array as an untyped address.
		if (TEST_FIELD_BIT(((s_unit_seat_definition *)definition->unit.seats.address)
			[unit->parent_seat_index].flags.is_boarding_seat))
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_boarding);
			game_engine_event_set_cause_player(unit->controlling_player, &event);
			game_engine_event_send(&event);
			game_results_add_medal(unit->controlling_player & k_player_slot_mask, _medal_boarding, 1);
		}
	}
}

// Returns true if no side survives or only one of several survives. Without an engine both tests are false.
// The total counts participating teams or, in individual games, all occupied player records,
// including those of players who left.
// A remaining player with a valid team counts if the connected flag is clear, the player has a unit or
// neither a hold nor a life limit blocks respawn.
// On success, writes the sole survivor to winner. A false return or no survivors leaves winner unchanged.
// In single-defender flag and bomb games, writes NONE if only the defender survives but another team has players.
// If supplied, few_teams gets the same test for sides with remaining players, even those out of lives.
// @retail 0x158d20
bool game_engine_find_last_side_in_play(long *winner, bool *few_teams)
{
	bool result = false;
	bool too_few_teams = false;
	bool *const *few_teams_reference = &few_teams;
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get())
	{
		long player_index = NONE;
		long active_count;
		long team_count;
		long total = (short)game_engine_count_sides();
		game_engine_count_teams_still_in_play(&player_index, &active_count, &team_count);
		if (total > 1)
		{
			result = active_count < 2;
			too_few_teams = team_count < 2;
		}
		else
		{
			result = active_count <= 0;
			too_few_teams = team_count <= 0;
		}
		if (result && active_count == 1 && player_index != NONE)
		{
			if (game_engine_is_team_game())
			{
				*winner = engine_player_get(player_index)->team;
				// Flag and bomb games store their objective table at the start of the game type's state.
				if (!too_few_teams &&
					(g_current_game->engine_index == _match_engine_capture_the_flag ||
						g_current_game->engine_index == _match_engine_assault) &&
					g_current_game->team_mode == _variant_one_team_objective &&
					((s_slot_table *)&globals->game_type_state)->defending_team == *winner)
					*winner = NONE;
			}
			else
				*winner = player_index;
		}
	}
	if (*few_teams_reference)
		**few_teams_reference = too_few_teams;
	return result;
}

// Advances the respawn countdown and returns whether the player may spawn now. Without an engine
// it returns true. Otherwise the round must be active and the player in play. Countdown events
// mark three, two and one seconds left and the final tick, which can precede permission to spawn.
// Any ready player can spawn on round ticks 0 through 3. After that the player's slot selects one tick in 32.
// @retail 0x15dd40
bool game_engine_update_player_respawn(long player_index)
{
	bool result = true;
	if (game_engine_get())
	{
		s_engine_player *player = engine_player_get(player_index);
		if (game_engine_player_is_in_play(player_index) && game_engine_is_round_active())
		{
			if (player->respawn_ticks > 0)
			{
				long ticks = g_game_time_globals->ticks_per_second;
				if (player->respawn_ticks == ticks * k_respawn_first_notice_seconds ||
					player->respawn_ticks == ticks * k_respawn_second_notice_seconds || player->respawn_ticks == ticks)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_respawn_countdown);
					event.cause_player_index = player_index;
					event.recipient_player_index = player_index;
					game_engine_event_send(&event);
				}
				else if (player->respawn_ticks == 1)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_respawning);
					event.cause_player_index = player_index;
					event.recipient_player_index = player_index;
					game_engine_event_send(&event);
				}
				player->respawn_ticks--;
				player->respawn_seconds = player->respawn_ticks / g_game_time_globals->ticks_per_second;
				player->respawn_seconds = player->respawn_seconds < 0 ? 0 : player->respawn_seconds > k_maximum_respawn_seconds ? k_maximum_respawn_seconds : player->respawn_seconds;
				game_engine_player_mark_changed((short)player_index, k_player_update_respawn_seconds_flag);
			}
			result = player->respawn_ticks == 0;
			if (result)
			{
				long elapsed = g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time;
				if (elapsed >= 0 && elapsed > k_last_unstaggered_spawn_tick &&
					elapsed % k_respawn_stagger_ticks != (player_index & k_player_slot_mask) % k_respawn_stagger_ticks)
					result = false;
			}
		}
		else
			result = false;
	}
	return result;
}

/* Returns true if a game engine exists and the current round state is active.
   Except on distributed clients, the requested round state must also be active.
   This copy of game_engine_is_round_active keeps the test inline in the survivor check. */
static inline bool engine_running_inline()
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	bool mode_gate_open = false;

	if (g_game_engine_table[globals->engine_index] && globals->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			globals->requested_round_state == _match_round_active))
		mode_gate_open = true;

	return mode_gate_open;
}

// Requests the end of an active round if no side survives or only one of several survives. Too few sides
// with players, a round limit or a win limit can also end the game. Distributed clients only credit the
// winner.
// @retail 0x15ba20
void game_engine_check_round_survivors(void)
{
	long winner = NONE;
	bool few_teams = false;
	if (engine_running_inline() && game_engine_find_last_side_in_play(&winner, &few_teams))
		game_engine_win_round(winner, few_teams);
}

// Reports a returning player to the engine and updates the results roster.
// Except on distributed clients, updates team membership in team games and announces the return.
// @retail 0x157ed0
void game_engine_on_player_rejoined(long player_index)
{
	if (game_engine_get())
	{
		long index = player_index & k_player_slot_mask;
		if (g_current_game->simulation_mode != _simulation_distributed_client && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->on_player_returned(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_rejoined);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_send_inline(&event);
		}
		game_results_rearrange_players();
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[k_games_played_stat].minimum;
			long maximum = g_game_results_statistic_table[k_games_played_stat].maximum;
			if (index != NONE)
			{
				s_game_results_counter *counter = &g_game_results.counters.player_counters[index][k_games_played_stat];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

/* Marks a player's speed factor for comparison before the host sends updates to other machines.
   Only the host marks locally owned entities.
   Both state tests from simulation_entity_mark_changed are inlined here to match the original's code. */
static __forceinline void engine_player_scale_mark_dirty(short index)
{
	if (game_engine_get())
	{
		long identifier = game_engine_multiplayer_state()->player_entity_indices[index];
		if (identifier != NONE)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			long role = world->role;
			if ((role == _world_distributed_authority || role == _world_distributed_client) &&
				role != _world_synchronous_client && role != _world_distributed_client)
			{
				c_simulation_entity_database *pool = &world->distribution->entity_store;
				if (pool->slot_table->slots[identifier & k_entity_index_mask].is_locally_owned)
				{
					s_simulation_entity *entry = &pool->entries[identifier & k_entity_index_mask];
					entry->dirty_fields |= (dword)k_player_update_speed_multiplier_flag;
				}
			}
		}
	}
}

// Moves each player unit's speed factor toward the engine's target, or 1.0 without an engine.
// It falls at once and rises by 0.15 a second, even for players who have left.
// @retail 0x15c000
void game_engine_update_player_speeds(void)
{
	s_engine_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		// The iterator exposes only part of the player. The full record includes the speed.
		s_player_datum *player = (s_player_datum *)iterator.player;
		real current = player->speed_scale;
		real target = 1.0f;
		c_game_engine_interface *engine = game_engine_get();
		if (engine)
			target = engine->get_player_speed_multiplier(iterator.player_index);
		if (current != target)
		{
			long index = iterator.player_index & k_player_slot_mask;
			if (current > target)
				current = target;
			else
			{
				current += k_speed_recovery_per_second / g_game_time_globals->ticks_per_second;
				current = current < 0.0f ? 0.0f : current > target ? target : current;
			}
			player->speed_scale = current;
			engine_player_scale_mark_dirty((short)index);
		}
	}
}

// Reports a hit to the active engine and requests a damage marker even without an engine. An invalid
// victim skips both actions. An invalid attacker becomes NONE. The marker can wait behind another
// activity and is ignored on distributed clients.
// @retail 0x15cbf0
void game_engine_player_take_hit(long attacker_index, long victim_index, bool nonhostile)
{
	if (!datum_get_inlined(g_player_records, attacker_index))
		attacker_index = NONE;
	if (!datum_get_inlined(g_player_records, victim_index))
		victim_index = NONE;
	if (victim_index != NONE)
		player_marker_set_activity(victim_index, k_marker_activity_damaged);
	c_game_engine_interface *engine = game_engine_get();
	if (engine && victim_index != NONE)
		engine->on_player_hit(attacker_index, victim_index, nonhostile);
}

/* Row border fields of s_scoreboard_player_entry in game_engine_scoreboard.cpp. The border uses the
   name cell's bounds and text color. Flags mark the cells in use to its right. */
struct s_engine_border_state
{
	byte unknown00[0x90];
	short_rectangle2d bounds;
	byte unknown98[0xb4 - 0x98];
	color4f color;
	byte unknownc4[0x138 - 0xc4];
	bool has_rounds_column;
	byte unknown139[0x180 - 0x139];
	bool has_score_column;
	byte unknown181[0x1c0 - 0x181];
	bool has_connection_indicator;
};

// Draws a border around the row of a player on the scoreboard. Its opacity pulses once every two seconds.
// @retail 0x15ff80
void score_panel_draw_row_border(s_engine_border_state const *state)
{
	short_rectangle2d bounds = state->bounds;
	color4f color = state->color;
	color.alpha = ((sinf((real)g_game_time_globals->game_time * k_border_phase_per_second / g_game_time_globals->ticks_per_second) + 1.0f) * 0.5f) * color.alpha;
	bounds.left -= k_player_name_offset;
	bounds.right += (state->has_connection_indicator ? k_connection_column_width : 0) +
		(state->has_score_column ? k_score_column_width : 0) + (state->has_rounds_column ? k_rounds_column_width : 0);
	short_rectangle2d border;
	border.top = bounds.top - 1;
	border.left = bounds.left;
	border.right = bounds.right;
	border.bottom = bounds.top;
	solid_rectangle_draw(&border, &color);
	border.right = bounds.right + 1;
	short bottom = bounds.bottom + 1;
	border.left = bounds.right;
	border.top = bounds.top - 1;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
	border.left = bounds.left;
	border.top = bounds.bottom;
	border.right = bounds.right;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
	border.left = bounds.left - 1;
	border.top = bounds.top - 1;
	border.right = bounds.left;
	border.bottom = bottom;
	solid_rectangle_draw(&border, &color);
}

// Holds respawns for remaining players who would exceed the living player limit or break team balance.
// Clears the hold for players with units. Distributed clients skip this check.
// @retail 0x15ed60
void game_engine_update_respawn_holds(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.player_slot = NONE;
		iterator.player_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.player_index;
			bool blocked = false;
			if (player_respawn_is_queued(player_index) || player_respawn_is_balance_limited(player_index))
				blocked = true;
			s_engine_player *player = iterator.player;
			if (blocked != (bool)((player->flags >> k_player_respawn_hold_bit) & 1))
			{
				if (blocked)
					player->flags |= k_player_respawn_hold_flag;
				else
					player->flags &= ~k_player_respawn_hold_flag;
				game_engine_player_mark_dirty((short)player_index, k_player_update_respawn_hold_flag);
			}
		}
	}
}

// Name fading and the timer update use short views of the player record to match the original's code.
struct s_engine_player_fade
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x1a0 - 0x30];
	long name_target_index;
	byte unknown1a4[2];
	char seat_ticks;
	char dead_ticks;
	byte unknown1a8[2];
	short name_opacity;
};

// Returns the opacity, from 0 to 1, of the name over the target player's head in another player's view.
// A target without a unit has no visible name. Camouflage dims the name.
// With no unit and a running death timer, the viewer sees names fade in over one second. Otherwise, as
// aim changes, the old name fades out before the new one appears. When both units share a root object, a
// set seat timer takes precedence. It starts when the viewer sits down, showing the name for one second
// and fading it out over the next.
// @retail 0x159690
real player_name_get_opacity(long player_index, long target_index)
{
	s_engine_player_fade *player = (s_engine_player_fade *)engine_player_get(player_index);
	s_engine_player_fade *target = (s_engine_player_fade *)engine_player_get(target_index);
	real result = 0.0f;
	long target_unit = target->unit_index;
	if (target->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE && player->dead_ticks != NONE)
		{
			real amount = 1.0f - (real)player->dead_ticks / g_game_time_globals->ticks_per_second;
			amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
			result = powf(amount, k_label_fade_exponent);
		}
		else
		{
			if (player->name_target_index == target_index)
			{
				long opacity = player->name_opacity < k_full_name_opacity ? player->name_opacity : k_full_name_opacity;
				result = powf(opacity * k_name_opacity_scale, k_label_fade_exponent);
			}
			char seat_ticks = player->seat_ticks;
			if (seat_ticks != NONE && unit_index != NONE && object_get_root(unit_index) == object_get_root(target_unit))
			{
				real amount = (real)seat_ticks / g_game_time_globals->ticks_per_second;
				amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
				result = powf(amount, k_label_fade_exponent);
			}
		}
		if (result > 0.0f)
		{
			s_unit_record *unit = (s_unit_record *)engine_object_get(target_unit);
			real amount = unit->camouflage_strength < 0.0f ? 0.0f : unit->camouflage_strength > 1.0f ? 1.0f : unit->camouflage_strength;
			result *= 1.0f - amount;
		}
	}
	return result;
}

// Sets up a new player and reports the join to the active engine. Without an engine nothing changes.
// Except on distributed clients, resets the player's statborg row, sets starting lives and updates
// membership in team games. The results roster is updated separately. After the first second
// the game dispatches a join event. Playback depends on a response for a local player.
// @retail 0x157be0
void game_engine_on_player_joined(dword player_index)
{
	if (game_engine_get())
	{
		long index = player_index & k_player_slot_mask;
		// The game's settings are read through engine_options() here to match the original's code.
		if (engine_options()->simulation_mode != _simulation_distributed_client && game_engine_is_team_variant())
			game_engine_update_teams_with_players();
		game_engine_get()->on_player_joined(player_index);
		s_statborg *statistics = game_engine_statborg_inline();
		if (engine_options()->simulation_mode != _simulation_distributed_client)
			game_engine_reset_player_statistics(player_index, (s_statborg_columns *)statistics);
		if ((real)g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick > k_join_notice_delay_seconds)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_joined);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_dispatch(&event);
		}
		if (engine_options()->simulation_mode != _simulation_distributed_client)
		{
			s_engine_player *player = engine_player_get(player_index);
			long lives = engine_options()->starting_life_count;
			player->remaining_life_count = (short)(lives ? lives : NONE);
			game_engine_player_mark_dirty((short)index, k_player_update_lives_flag);
		}
		s_engine_player *player = engine_player_get(player_index);
		if (player->local_index != NONE)
		{
			game_engine_multiplayer_state()->local_fades[player->local_index] = 1.0f;
			game_engine_multiplayer_state()->geometry_wait_flags |= 1 << player->local_index;
		}
		game_results_rearrange_players();
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[k_games_played_stat].minimum;
			long maximum = g_game_results_statistic_table[k_games_played_stat].maximum;
			if (index != NONE)
			{
				s_game_results_counter *counter = &g_game_results.counters.player_counters[index][k_games_played_stat];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

/* A status message number and two handles into a separate list of localized strings. */
struct s_engine_notice_definition
{
	byte unknown00[4];
	short type;
	byte unknown06[2];
	long text_handle;
	long team_text_handle;
	byte unknown10[0x1c - 0x10];
};

/* The runtime block of the multiplayer globals, as far as the status messages need it. */
struct s_engine_notice_settings
{
	byte unknown00[0x8c];
	long string_list_tag_index;
	byte unknown90[0x538 - 0x90];
	long notice_count;
	s_engine_notice_definition *notices;
};

/* The multiplayer globals tag (s_multiplayer_globals), with the runtime block read as the record above. */
struct s_engine_notice_root
{
	byte unknown00[0xc];
	s_engine_notice_settings *settings;
};

/* Status message numbers (s_engine_notice_definition::type). */
enum
{
	_notice_no_team = 1,
	_notice_waiting_to_spawn = 2,
	_notice_respawn_held = 3,
	_notice_out_of_lives = 4,
	_notice_leading = 5,
	_notice_tied = 6,
	_notice_behind = 7,
	_notice_win = 8,
	_notice_draw = 9,
	_notice_loss = 10,
	_notice_countdown = 17,
	_notice_round_start = 18,
	_notice_lives = 22,
	_notice_two_lives = 23,
	_notice_last_life = 24,
	_notice_leading_no_score_limit = 25,
	_notice_tied_no_score_limit = 26,
	_notice_behind_no_score_limit = 27
};

enum
{
	/* String handles for game_engine_get_localized_text. */
	k_game_over_text = 0x0c000108,
	k_round_over_text = 0x0d000109,
	k_waiting_text = 0x1900010a
};

// Formats the local player's status and returns true if a message is selected, even if untranslated.
// The player must be local. Substitutions use the current view's player. The size is in wide characters.
// During play a nonzero low byte of suppress_score hides lead, tie and trailing notices.
// A rejected notice during active play clears the buffer. With no engine or no matching state, returns
// false and leaves the buffer alone.
// @retail 0x15f120
bool game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score)
{
	long user_index = engine_player_get(player_index)->local_index;
	bool result = false;
	if (game_engine_get())
	{
		short state = game_engine_multiplayer_state()->round_state;
		if (state == _match_round_active)
		{
			// Team games use the team text handle even if it is missing.
			if (g_game_engine_local_state.players[user_index].notice_type != NONE && g_game_engine_local_state.players[user_index].notice_definition_index != NONE)
			{
				s_engine_notice_settings *settings = ((s_engine_notice_root *)g_tag_instances[
					g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->settings;
				s_engine_notice_definition *definition = &settings->notices[g_game_engine_local_state.players[user_index].notice_definition_index];
				long string_handle = game_engine_is_team_game() ? definition->team_text_handle : definition->text_handle;
				if ((!(byte)suppress_score || (g_game_engine_local_state.players[user_index].notice_type != _notice_leading_no_score_limit &&
					g_game_engine_local_state.players[user_index].notice_type != _notice_leading &&
					g_game_engine_local_state.players[user_index].notice_type != _notice_tied_no_score_limit &&
					g_game_engine_local_state.players[user_index].notice_type != _notice_tied &&
					g_game_engine_local_state.players[user_index].notice_type != _notice_behind_no_score_limit &&
					g_game_engine_local_state.players[user_index].notice_type != _notice_behind)) && string_handle != NONE && string_handle != 0)
				{
					word text[k_engine_text_capacity];
					text[0] = 0;
					localized_text_copy(settings->string_list_tag_index, string_handle, text);
					game_engine_event_format_text(text, size, buffer, 0);
					result = true;
				}
				else
				{
					buffer[0] = 0;
				}
			}
			else
			{
				buffer[0] = 0;
			}
		}
		// Game over takes precedence over the end of a round.
		else if (g_current_game->finish_countdown_started)
		{
			word text[k_engine_text_capacity];
			text[0] = 0;
			game_engine_get_localized_text(k_game_over_text, text);
			unicode_string_format_get_length(buffer, size, text);
			result = true;
		}
		else if (state == _match_round_ended)
		{
			word text[k_engine_text_capacity];
			text[0] = 0;
			game_engine_get_localized_text(k_round_over_text, text);
			unicode_string_format_get_length(buffer, size, text);
			result = true;
		}
		else if (state == _match_round_waiting)
		{
			word text[k_engine_text_capacity];
			text[0] = 0;
			game_engine_get_localized_text(k_waiting_text, text);
			unicode_string_format_get_length(buffer, size, text);
			result = true;
		}
	}
	return result;
}

// Returns the player's status message number, or NONE if none applies.
// Shared rules fill in or override the game type's message when allowed.
// Standings never replace another message.
// @retail 0x15ee30
long game_engine_choose_status_message(long player_index)
{
	long const *player_reference = &player_index;
	// override_status and tied occupy adjacent bytes on the stack to match the original's code.
	struct
	{
		byte padding[2];
		bool override_status;
		bool tied;
	} status;
	status.override_status = false;
	long result = game_engine_get()->get_player_status_message(*player_reference, (byte *)&status.override_status);
	if (status.override_status || result == NONE)
	{
		bool leading;

		// During the finish countdown, the current round scores decide the win, draw or loss notice.
		// This notice takes precedence over spawn and clock messages.
		if (g_current_game->finish_countdown_started)
		{
			game_engine_get_player_standing(*player_reference, &leading, &status.tied);
			if (leading)
				result = status.tied ? _notice_draw : _notice_win;
			else
				result = _notice_loss;
		}
		else
		{
			s_engine_player *player = engine_player_get(*player_reference);
			long round_seconds = game_engine_multiplayer_state()->round_time;

			// Explain why the player is waiting for a unit.
			if (player->unit_index == NONE)
			{
				if (player->team == NONE)
					result = _notice_no_team;
				else if (player_is_out_of_lives(*player_reference))
					result = _notice_out_of_lives;
				else if (player->flags & k_player_respawn_hold_flag)
					result = _notice_respawn_held;
				else if (player->respawn_ticks >= 0)
					result = _notice_waiting_to_spawn;
			}
			else
			{
				// Limited lives take priority for the first three seconds alive. The game type's message
				// can then resume.
				long duration = k_short_notice_seconds * g_game_time_globals->ticks_per_second;
				if (player->alive_ticks < duration && g_current_game->lives_per_round)
				{
					long lives = player->remaining_life_count;
					if (lives == 1)
						result = _notice_last_life;
					else
						result = lives == 2 ? _notice_two_lives : _notice_lives;
				}
				else
				{
					long elapsed = g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time;
					elapsed = elapsed < 0 ? 0 : elapsed;
					long const *elapsed_reference = &elapsed;

					if (*elapsed_reference < duration)
						result = _notice_round_start;
					else if (round_seconds != NONE && round_seconds != 0 && round_seconds < k_countdown_notice_threshold)
						result = _notice_countdown;
					else if (result == NONE)
					{
						bool no_score_limit = g_current_game->score_to_win == 0;
						game_engine_get_player_standing(*player_reference, &leading, &status.tied);
						if (leading)
							result = !status.tied ?
								(no_score_limit ? _notice_leading_no_score_limit : _notice_leading) :
								(no_score_limit ? _notice_tied_no_score_limit : _notice_tied);
						else
							result = no_score_limit ? _notice_behind_no_score_limit : _notice_behind;
					}
				}
			}
		}
	}
	return result;
}

// Chooses the status message of each local player and looks up its definition when it changes.
// @retail 0x15ebd0
void game_engine_update_status_messages(void)
{
	for (long user_index = local_player_next_inline(NONE); user_index != NONE; user_index = local_player_next_inline(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_local_player_assignments->players_by_user[user_index];
			if (player_index != NONE)
			{
				long type = game_engine_choose_status_message(player_index);
				if (type != g_game_engine_local_state.players[user_index].notice_type)
				{
					s_engine_notice_settings *settings = ((s_engine_notice_root *)g_tag_instances[
						g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->settings;
					g_game_engine_local_state.players[user_index].notice_type = type;
					g_game_engine_local_state.players[user_index].notice_reset_value = 0;
					g_game_engine_local_state.players[user_index].notice_definition_index = NONE;
					for (long i = 0; i < settings->notice_count; i++)
					{
						if (settings->notices[i].type == type)
						{
							g_game_engine_local_state.players[user_index].notice_definition_index = i;
							break;
						}
					}
				}
			}
		}
	}
}

/* The two halves of the ID of the game, which all its machines know. The random weapon set is drawn from them. Both
   are copied together before the draw. */
struct s_game_id_halves
{
	long game_id_low;
	long game_id_high;
};

enum
{
	k_random_weapon_set_count = 17,
	k_first_random_weapon_set = _weapon_set_rockets
};

// Returns the weapon tag for this map pickup under the selected weapon set, or NONE for no weapon.
// Unlisted weapons keep their tags. The default setting keeps every weapon.
// e_weapon_set_choice numbers the sets. _listed_weapon_* numbers slots in the multiplayer weapon list.
// Each inner switch selects the resulting slot. Slots with no case stay unchanged.
// Even an explicit case can keep the original weapon.
// Set 19 uses the game ID to pick the same set from 2 to 18 throughout the game.
// @retail 0x15a640
long game_engine_apply_weapon_set(long tag_index)
{
	long index = game_engine_find_swappable_weapon(tag_index);
	if (index != NONE)
	{
		// A shared seed gives every placement the same random weapon set.
		long weapon_set = g_current_game->signed_map_pickup_palette;
		if (weapon_set == k_random_weapon_set)
		{
			s_game_id_halves ids = { g_current_game->game_id_low, g_current_game->game_id_high };
			dword seed = (ids.game_id_low ^ ids.game_id_high) * k_random_multiplier + k_random_increment;
			weapon_set = (long)(seed >> k_random_result_shift) % k_random_weapon_set_count + k_first_random_weapon_set;
		}

		// Set 1 removes every listed weapon. Sets 2 through 5 replace them all by one weapon. The later sets choose the
		// replacement by the weapon.
		switch (weapon_set)
		{
		case _weapon_set_none:
			index = NONE;
			break;
		case _weapon_set_rockets:
			index = _listed_weapon_rocket_launcher;
			break;
		case _weapon_set_shotguns:
			index = _listed_weapon_shotgun;
			break;
		case _weapon_set_swords:
			index = _listed_weapon_sword;
			break;
		case _weapon_set_brute:
			index = _listed_weapon_brute;
			break;

		case _weapon_set_slots_0_2_to_7_and_9:
			switch (index)
			{
			case _listed_weapon_slot_1:
				index = _listed_weapon_pistol;
				break;
			case _listed_weapon_slot_8:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_rifle:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_11:
				index = _listed_weapon_shotgun;
				break;
			case _listed_weapon_brute:
				index = _listed_weapon_rocket_launcher;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_sniper_rifle;
				break;
			case _listed_weapon_sword:
				index = _listed_weapon_shotgun;
				break;
			case _listed_weapon_slot_15:
				index = _listed_weapon_rocket_launcher;
				break;
			case _listed_weapon_slot_16:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_17:
				index = _listed_weapon_rocket_launcher;
				break;
			}
			break;

		case _weapon_set_slots_1_and_10_to_17:
			switch (index)
			{
			case _listed_weapon_pistol:
				index = _listed_weapon_slot_1;
				break;
			case _listed_weapon_shotgun:
				index = _listed_weapon_sword;
				break;
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_slot_13;
				break;
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_brute;
				break;
			case _listed_weapon_plasma_pistol:
				index = _listed_weapon_slot_1;
				break;
			case _listed_weapon_slot_7:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_slot_8:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_needler:
				index = _listed_weapon_slot_1;
				break;
			}
			break;

		case _weapon_set_rockets_brute_and_slot_15:
			switch (index)
			{
			case _listed_weapon_pistol:
			case _listed_weapon_slot_1:
			case _listed_weapon_shotgun:
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_rocket_launcher;
				break;
			case _listed_weapon_sniper_rifle:
			case _listed_weapon_needler:
			case _listed_weapon_slot_13:
			case _listed_weapon_slot_16:
				index = _listed_weapon_slot_15;
				break;
			case _listed_weapon_plasma_pistol:
			case _listed_weapon_slot_7:
			case _listed_weapon_slot_8:
			case _listed_weapon_rifle:
			case _listed_weapon_slot_11:
			case _listed_weapon_sword:
				index = _listed_weapon_brute;
				break;
			}
			break;

		case _weapon_set_pistol_group:
			switch (index)
			{
			case _listed_weapon_shotgun:
				index = _listed_weapon_pistol;
				break;
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_slot_1;
				break;
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_pistol;
				break;
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_needler;
				break;
			case _listed_weapon_rifle:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_11:
				index = _listed_weapon_plasma_pistol;
				break;
			case _listed_weapon_brute:
				index = _listed_weapon_needler;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_sword:
				index = _listed_weapon_plasma_pistol;
				break;
			case _listed_weapon_slot_15:
				index = _listed_weapon_plasma_pistol;
				break;
			case _listed_weapon_slot_16:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_17:
				index = _listed_weapon_slot_8;
				break;
			}
			break;

		case _weapon_set_without_pistol_group:
			switch (index)
			{
			case _listed_weapon_pistol:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_1:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_plasma_pistol:
				index = _listed_weapon_shotgun;
				break;
			case _listed_weapon_slot_7:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_slot_8:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_needler:
				index = _listed_weapon_rifle;
				break;
			}
			break;

		case _weapon_set_rifles:
			switch (index)
			{
			case _listed_weapon_pistol:
			case _listed_weapon_slot_1:
			case _listed_weapon_shotgun:
			case _listed_weapon_battle_rifle:
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_plasma_pistol:
			case _listed_weapon_slot_7:
			case _listed_weapon_slot_8:
			case _listed_weapon_needler:
			case _listed_weapon_rifle:
			case _listed_weapon_slot_11:
			case _listed_weapon_brute:
			case _listed_weapon_sword:
			case _listed_weapon_slot_15:
				index = _listed_weapon_rifle;
				break;
			}
			break;

		case _weapon_set_sniper_and_slot_13:
			switch (index)
			{
			case _listed_weapon_pistol:
			case _listed_weapon_slot_1:
			case _listed_weapon_shotgun:
			case _listed_weapon_battle_rifle:
			case _listed_weapon_sniper_rifle:
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_sniper_rifle;
				break;
			case _listed_weapon_plasma_pistol:
			case _listed_weapon_slot_7:
			case _listed_weapon_slot_8:
			case _listed_weapon_needler:
			case _listed_weapon_rifle:
			case _listed_weapon_slot_11:
			case _listed_weapon_brute:
			case _listed_weapon_slot_13:
			case _listed_weapon_sword:
			case _listed_weapon_slot_15:
			case _listed_weapon_slot_16:
			case _listed_weapon_slot_17:
				index = _listed_weapon_slot_13;
				break;
			}
			break;

		case _weapon_set_replace_sniper_and_slot_13:
			switch (index)
			{
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_rifle;
				break;
			}
			break;

		case _weapon_set_pistol_pair:
			switch (index)
			{
			case _listed_weapon_pistol:
			case _listed_weapon_slot_1:
			case _listed_weapon_shotgun:
			case _listed_weapon_battle_rifle:
			case _listed_weapon_sniper_rifle:
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_pistol;
				break;
			case _listed_weapon_plasma_pistol:
			case _listed_weapon_slot_7:
			case _listed_weapon_slot_8:
			case _listed_weapon_needler:
			case _listed_weapon_rifle:
			case _listed_weapon_slot_11:
			case _listed_weapon_brute:
			case _listed_weapon_slot_13:
			case _listed_weapon_sword:
			case _listed_weapon_slot_15:
			case _listed_weapon_slot_16:
			case _listed_weapon_slot_17:
				index = _listed_weapon_plasma_pistol;
				break;
			}
			break;

		case _weapon_set_plasma_pistol_and_slots_7_8:
			switch (index)
			{
			case _listed_weapon_pistol:
				index = _listed_weapon_plasma_pistol;
				break;
			case _listed_weapon_slot_1:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_shotgun:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_slot_8;
				break;
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_slot_8;
				break;
			case _listed_weapon_needler:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_rifle:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_11:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_brute:
				index = _listed_weapon_slot_8;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_sword:
				index = _listed_weapon_slot_8;
				break;
			case _listed_weapon_slot_15:
				index = _listed_weapon_slot_8;
				break;
			case _listed_weapon_slot_16:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_17:
				index = _listed_weapon_slot_8;
				break;
			}
			break;

		case _weapon_set_slots_0_to_5:
			switch (index)
			{
			case _listed_weapon_plasma_pistol:
				index = _listed_weapon_pistol;
				break;
			case _listed_weapon_slot_7:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_8:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_needler:
				index = _listed_weapon_slot_1;
				break;
			case _listed_weapon_rifle:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_11:
				index = _listed_weapon_slot_1;
				break;
			case _listed_weapon_brute:
				index = _listed_weapon_rocket_launcher;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_sniper_rifle;
				break;
			case _listed_weapon_sword:
				index = _listed_weapon_shotgun;
				break;
			case _listed_weapon_slot_15:
				index = _listed_weapon_rocket_launcher;
				break;
			case _listed_weapon_slot_16:
				index = _listed_weapon_battle_rifle;
				break;
			case _listed_weapon_slot_17:
				index = _listed_weapon_rocket_launcher;
				break;
			}
			break;

		case _weapon_set_slots_6_to_15:
			switch (index)
			{
			case _listed_weapon_pistol:
				index = _listed_weapon_plasma_pistol;
				break;
			case _listed_weapon_slot_1:
			case _listed_weapon_shotgun:
				index = _listed_weapon_needler;
				break;
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_rifle;
				break;
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_slot_13;
				break;
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_brute;
				break;
			case _listed_weapon_slot_16:
				index = _listed_weapon_slot_7;
				break;
			case _listed_weapon_slot_17:
				index = _listed_weapon_slot_8;
				break;
			}
			break;

		case _weapon_set_first_sixteen_to_slot_16:
			switch (index)
			{
			case _listed_weapon_pistol:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_1:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_shotgun:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_battle_rifle:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_sniper_rifle:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_rocket_launcher:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_plasma_pistol:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_7:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_8:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_needler:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_rifle:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_11:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_brute:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_13:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_sword:
				index = _listed_weapon_slot_16;
				break;
			case _listed_weapon_slot_15:
				index = _listed_weapon_slot_16;
				break;
			}
			break;
		}

		// Look up the selected slot unless this set removes the weapon.
		long result = NONE;
		if (index != NONE)
		{
			s_multiplayer_globals_data *settings = multiplayer_globals_data();
			result = settings->weapons[index].tag_index;
		}
		return result;
	}
	return tag_index;
}

// Rounds a duration to whole ticks at the current game speed.
static inline long engine_seconds_to_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

/* What game_engine_player_death reads from the damage byte beside the damage type. */
enum
{
	/* The top two bits of a damage byte as a number, from k_damage_lethal_region and
	   k_damage_from_behind_or_attachment. */
	k_damage_modifier_shift = 6,
	_modifier_headshot = 1,
	_modifier_stealth_or_stuck = 2,
	_modifier_collision = 3
};

/* What set a kill apart, for c_game_engine_interface::on_player_kill. A chain counts rapid kills, a streak the kills
   of one life. */
enum
{
	_kill_award_melee = 0,
	_kill_award_collision = 1,
	_kill_award_stuck = 2,
	_kill_award_chain_2 = 3,
	_kill_award_chain_3 = 4,
	_kill_award_chain_4 = 5,
	_kill_award_chain_5 = 6,
	_kill_award_chain_6 = 7,
	_kill_award_chain_7 = 8,
	_kill_award_streak_5 = 9,
	_kill_award_streak_10 = 10,
	_kill_award_streak_15 = 11,
	_kill_award_streak_20 = 12,
	_kill_award_extended_streak = 13,
	_kill_award_headshot = 14
};

/* Subtypes of the event group _game_event_group_kill_bonus. */
enum
{
	_bonus_chain_2 = 0,
	_bonus_chain_3 = 1,
	_bonus_chain_4 = 2,
	_bonus_streak_5 = 3,
	_bonus_streak_10 = 4,
	_bonus_end_streak = 6,
	_bonus_chain_5 = 7,
	_bonus_chain_6 = 8,
	_bonus_chain_7 = 9,
	_bonus_streak_15 = 10,
	_bonus_streak_20 = 11,
	_bonus_extended_streak = 12
};

// Sets the respawn countdown and reports the kill to the game type. Without an engine nothing changes.
// Spawn permission is checked later. A death event needs a selected subtype and is sent only
// outside distributed client mode.
// The attacker can be NONE. Medals require a credited kill of another player.
// The low six bits of damage give its kind (e_damage_reporting_kind), and the top two modify the attack (_modifier_*).
// @retail 0x15ce70
void game_engine_player_death(long attacker_index, long victim_index, bool kill_uncredited, byte damage)
{
	if (!game_engine_get())
		return;
	s_engine_player *victim = engine_player_get(victim_index);
	long kill_award = NONE;
	long damage_type = damage & k_damage_reporting_mask;
	long damage_modifier = damage >> k_damage_modifier_shift;
	bool melee = damage_type == _damage_melee_ordinary || damage_type == _damage_melee_1a ||
		damage_type == _damage_melee_18 || damage_type == _damage_melee_17 || damage_type == _damage_melee_battery_drain;

	// Suicide adds to the victim's penalty. A friendly kill adds to the attacker's next respawn delay
	// only if the victim's countdown is zero.
	victim->death_round_ticks = MAX(0, g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time);
	if (attacker_index != NONE)
	{
		bool distinct_players = attacker_index != victim_index;
		bool are_enemies = game_engine_teams_are_hostile(engine_player_get(attacker_index)->team, victim->team);
		if (!distinct_players)
			victim->respawn_penalty_ticks += engine_seconds_to_ticks((real)g_current_game->suicide_penalty_time);
		else if (!are_enemies && !victim->respawn_ticks)
			engine_player_get(attacker_index)->respawn_penalty_ticks += game_time_seconds_to_ticks((real)g_current_game->betrayal_penalty_time);
	}
	if (g_current_game->game_mode == _game_mode_multiplayer && g_current_game->simulation_mode != _simulation_distributed_client && game_engine_is_round_active() && victim->remaining_life_count != NONE)
	{
		victim->remaining_life_count = (short)MAX(victim->remaining_life_count - 1, 0);
		game_engine_player_mark_changed((short)victim_index, k_player_update_lives_flag);
	}

	// The penalty sets the earliest respawn. The individual delay adds the variant's interval.
	// Both waits have a one-second minimum. Wave spacing uses the interval unchanged.
	// The signed timer view preserves the stack layout here. The network view stores unsigned words.
	s_player_marker_state *marker_state = (s_player_marker_state *)&game_engine_multiplayer_state()->players[(short)victim_index];
	long interval = engine_seconds_to_ticks((real)g_current_game->respawn_time);
	long minimum = engine_seconds_to_ticks(k_minimum_respawn_seconds);
	long penalty = victim->respawn_penalty_ticks;
	long delay = MAX(penalty, minimum);
	long total = MAX(penalty + interval, minimum);
	long mode = _variant_individual_respawn;
	if (game_engine_is_team_variant())
		mode = g_current_game->team_respawn_mode;

	// The ally search includes the victim and falls back to the individual delay. Waves skip as many
	// intervals as the minimum wait requires.
	switch (mode)
	{
	case _variant_respawn_with_teammate:
		player_join_team_respawn(victim_index, total, delay);
		break;
	case _variant_respawn_in_waves:
	{
		long now = MAX(0, g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time);
		long next = (now / interval + 1) * interval;
		while (next < now + delay)
			next += interval;
		victim->respawn_ticks = next - now;
		break;
	}
	case _variant_individual_respawn:
		victim->respawn_ticks = total;
		break;
	}
	victim->respawn_penalty_ticks = 0;
	if (victim->unit_index != NONE)
	{
		// Put the death marker at the head or fall back to the first node.
		s_object_marker marker;
		marker_state->has_death_marker = 1;
		object_find_markers(victim->unit_index, _marker_head, &marker, 1, false);
		marker_state->death_position = marker.matrix.position;
	}
	else
	{
		marker_state->has_death_marker = 0;
		marker_state->death_position = g_game_engine_invalid_death_position;
	}
	marker_state->death_marker_duration_ticks = (short)victim->respawn_ticks;
	marker_state->death_marker_remaining_ticks = (short)victim->respawn_ticks;
	if (game_engine_get())
	{
		long player_entity = game_engine_multiplayer_state()->player_entity_indices[(short)victim_index];
		if (player_entity != NONE)
			simulation_entity_mark_changed(player_entity, k_player_update_death_marker_flag);
	}

	// Choose the general announcement and the award for the game type.
	long subtype = NONE;
	if (damage_type != _damage_blocked_teleporter)
	{
		if (victim->flags & k_player_has_left_flag)
			subtype = _match_event_left;
		else if (attacker_index == NONE)
		{
			if (damage_type == _damage_fatal_fall)
				subtype = _match_event_fatal_fall;
			else if (damage_type != _damage_bomb_blast)
				subtype = _match_event_no_attacker;
		}
		else if (attacker_index == victim_index)
			subtype = damage_type == _damage_fatal_fall ? _match_event_fatal_fall : _match_event_suicide;
		else if (kill_uncredited)
			subtype = _match_event_betrayal;
		else
		{
			if (melee)
			{
				kill_award = _kill_award_melee;
				if (damage_modifier == _modifier_stealth_or_stuck)
					subtype = _match_event_stealth;
				else
					subtype = _match_event_melee;
			}
			else if (damage_type == _damage_collision || damage_modifier == _modifier_collision)
			{
				subtype = _match_event_collision;
				kill_award = _kill_award_collision;
			}
			else if (damage_type == _damage_sticky && damage_modifier == _modifier_stealth_or_stuck)
			{
				subtype = _match_event_stuck;
				kill_award = _kill_award_stuck;
			}
			else
				subtype = damage_type == _damage_sniper_medal_first || damage_type == _damage_sniper_medal_second ? _match_event_sniper_kill : _match_event_kill;
			if (damage_modifier == _modifier_headshot)
				kill_award = _kill_award_headshot;
		}
	}

	// Let the game type supply or replace the announcement.
	long override_subtype = game_engine_get()->get_kill_event(attacker_index, victim_index, kill_uncredited);
	if (override_subtype != NONE)
		subtype = override_subtype;
	if (subtype != NONE)
	{
		s_event event;
		game_engine_event_initialize_inline(&event, _game_event_group_general, subtype);
		if (attacker_index != NONE)
		{
			event.cause_player_index = attacker_index;
			event.cause_team = engine_player_get(attacker_index)->team;
		}
		game_engine_event_set_effect_player_inline(&event, victim_index);
		game_engine_event_send_inline(&event);
	}
	if (attacker_index != NONE && attacker_index != victim_index && !kill_uncredited)
	{
		long attacker_slot = attacker_index & k_player_slot_mask;
		// Award medals separately for rapid kills and kills in one life.
		long chain = game_engine_get_statborg()->players[attacker_slot].rapid_kill_chain;
		long streak = game_engine_get_statborg()->players[attacker_slot].kills_this_life;
		long victim_streak = game_engine_get_statborg()->players[victim_index & k_player_slot_mask].kills_this_life;
		if (chain >= 7)
			game_results_add_medal(attacker_slot, _medal_chain_7, 1);
		else if (chain == 6)
			game_results_add_medal(attacker_slot, _medal_chain_6, 1);
		else if (chain == 5)
			game_results_add_medal(attacker_slot, _medal_chain_5, 1);
		else if (chain == 4)
			game_results_add_medal(attacker_slot, _medal_chain_4, 1);
		else if (chain == 3)
			game_results_add_medal(attacker_slot, _medal_chain_3, 1);
		else if (chain == 2)
			game_results_add_medal(attacker_slot, _medal_chain_2, 1);
		if (streak == 5)
			game_results_add_medal(attacker_slot, _medal_streak_5, 1);
		else if (streak == 10)
			game_results_add_medal(attacker_slot, _medal_streak_10, 1);
		else if (streak == 15)
			game_results_add_medal(attacker_slot, _medal_streak_15, 1);
		else if (streak == 20)
			game_results_add_medal(attacker_slot, _medal_streak_20, 1);
		else if (streak == 25)
			game_results_add_medal(attacker_slot, _medal_streak_25, 1);

		// A kill can also earn medals for the way the attacker struck.
		if (damage_type == _damage_sniper_medal_first || damage_type == _damage_sniper_medal_second)
			game_results_add_medal(attacker_slot, _medal_sniper_kill, 1);
		if (damage_type == _damage_collision || damage_modifier == _modifier_collision)
			game_results_add_medal(attacker_slot, _medal_collision, 1);
		if (damage_type == _damage_sticky && damage_modifier == _modifier_stealth_or_stuck)
			game_results_add_medal(attacker_slot, _medal_stuck, 1);
		if (melee)
		{
			if (damage_modifier == _modifier_stealth_or_stuck)
				game_results_add_medal(attacker_slot, _medal_stealth, 1);
			else
				game_results_add_medal(attacker_slot, _medal_melee, 1);
		}

		// A rapid kill chain takes precedence over a streak for the extra announcement.
		long bonus_message = NONE;
		if (chain >= 7)
		{
			bonus_message = _bonus_chain_7;
			kill_award = _kill_award_chain_7;
		}
		else if (chain == 6)
		{
			bonus_message = _bonus_chain_6;
			kill_award = _kill_award_chain_6;
		}
		else if (chain == 5)
		{
			bonus_message = _bonus_chain_5;
			kill_award = _kill_award_chain_5;
		}
		else if (chain == 4)
		{
			bonus_message = _bonus_chain_4;
			kill_award = _kill_award_chain_4;
		}
		else if (chain == 3)
		{
			bonus_message = _bonus_chain_3;
			kill_award = _kill_award_chain_3;
		}
		else if (chain == 2)
		{
			bonus_message = _bonus_chain_2;
			kill_award = _kill_award_chain_2;
		}
		// Every fifth kill in one life can earn a bonus. A rapid kill chain takes priority
		// for both the announcement and the award passed to the game type.
		else if (streak == 5)
		{
			bonus_message = _bonus_streak_5;
			kill_award = _kill_award_streak_5;
		}
		else if (streak == 10)
		{
			bonus_message = _bonus_streak_10;
			kill_award = _kill_award_streak_10;
		}
		else if (streak == 15)
		{
			bonus_message = _bonus_streak_15;
			kill_award = _kill_award_streak_15;
		}
		else if (streak == 20)
		{
			bonus_message = _bonus_streak_20;
			kill_award = _kill_award_streak_20;
		}
		else if (streak > 20 && streak % 5 == 0)
		{
			bonus_message = _bonus_extended_streak;
			kill_award = _kill_award_extended_streak;
		}
		// Ending a streak of five or more earns an announcement only if neither a chain nor a streak
		// took priority. It adds no award.
		else if (victim_streak >= 5)
			bonus_message = _bonus_end_streak;

		// Send at most one bonus announcement per kill.
		if (bonus_message != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_kill_bonus, bonus_message);
			game_engine_event_set_cause_player(attacker_index, &event);
			game_engine_event_set_effect_player(&event, victim_index);
			game_engine_event_send(&event);
		}
	}
	game_engine_get()->on_player_kill(attacker_index, victim_index, kill_uncredited, kill_award);
}

enum
{
	k_lowest_display_score = -32768
};

#define k_zone_progress_maximum 63.0f

/* Current territory and neutralization or capture progress (0 to 63).
   Outside all territories, zone is NONE but progress can still decay. */
struct s_player_zone_progress
{
	byte previous_territory;
	char zone;
	byte progress;
	byte unknown03;
	byte following_timers[4];
};
CHECK_SIZE(s_player_zone_progress, 8);

/* HUD view of territory holders and player progress. Marker index NONE hides a territory.
   Each entry starts four bytes into the player record in s_territories_state, past two timers.
   It ends with the next player's timers or, for the last entry, the neutralization and capture limits. */
struct s_score_zone_view
{
	byte unknown00[0x15c];
	short marker_indices[k_hud_zone_capacity];
	long holders[k_hud_zone_capacity];
	short first_player_neutralization_ticks;
	short first_player_capture_ticks;
	s_player_zone_progress players[k_variant_player_limit];
	short count;
};
CHECK_OFFSET(s_score_zone_view, first_player_neutralization_ticks, 0x18c);
CHECK_OFFSET(s_score_zone_view, players, 0x190);
CHECK_OFFSET(s_score_zone_view, count, 0x210);

// Fills in the local player's score bar and returns true if the HUD can draw it.
// Requires a player, a score table and a team. Includes the best rival and territory bars. A unit is
// needed for the local bar showing bomb charge or progress toward neutralizing or capturing a territory.
// @retail 0x15f3a0
bool game_engine_build_score_display(long local_index, s_player_score_display *display)
{
	s_statborg *stats = game_engine_statborg_inline();
	long player_index = player_get_index(local_index);
	bool result = true;
	memset(display, 0, sizeof(*display));
	if (player_index != NONE && stats)
	{
		bool rounds = false;
		s_engine_player *player = engine_player_get(player_index);
		if (g_current_game->score_to_win == 1)
			rounds = true;
		if (player->team != NONE)
		{
			// The HUD ignores the game type field and shows the clock only for timed rounds.
			// The byte array in the game options holds the variant header and its wide name.
			unicode_string_snprintf(display->name, k_hud_variant_name_capacity, (word const *)L"%s", (word *)((s_game_variant *)g_current_game->variant_header)->name);
			c_game_engine_interface *engine = game_engine_get();
			if (engine)
			{
				switch (engine->get_type())
				{
				case _match_engine_capture_the_flag:
					display->score_display_type = _score_display_flag;
					break;
				case _match_engine_assault:
					display->score_display_type = _score_display_bomb;
					break;
				default:
					display->score_display_type = _score_display_normal;
					break;
				}
			}
			else
				display->score_display_type = _score_display_none;
			if (g_current_game->round_time_limit == 0)
				display->timer = false;
			else
			{
				display->timer = true;
				game_engine_get_clock_text(_text_token_round_time_left, display->timer_text, k_hud_score_text_capacity);
			}

			// In single-point games the bar tracks rounds won.
			if (rounds)
			{
				switch (g_current_game->round_limit)
				{
				case _variant_single_round:
					display->limit = 1;
					break;
				case _play_two_rounds:
					display->limit = 2;
					break;
				case _play_four_rounds:
					display->limit = 4;
					break;
				case _play_six_rounds:
					display->limit = 6;
					break;
				case _first_to_two_rounds:
					display->limit = 2;
					break;
				case _first_to_three_rounds:
					display->limit = 3;
					break;
				case _first_to_four_rounds:
					display->limit = 4;
					break;
				default:
					__assume(0);
				}
			}
			else
				display->limit = g_current_game->score_to_win;
			display->teams = game_engine_is_team_game();
			if (display->teams)
			{
				// Compare with the leading rival team that still has players.
				// The original code indexes one column of 16-bit scores throughout the search.
				// Selecting rounds_won or round_score at each read changes the generated code.
				long score_column = rounds ? k_rounds_won_field : k_round_score_field;
				long score = ((short *)&stats->teams[player->team])[score_column];
				display->player_index = NONE;
				display->rival_index = NONE;
				long best_score = k_lowest_display_score;
				long best = NONE;
				for (long team = 0; team < k_variant_team_limit; team++)
				{
					if (team != player->team && game_engine_team_has_players(team))
					{
						long candidate = ((short *)&stats->teams[team])[score_column];
						if (candidate > best_score)
						{
							best = team;
							best_score = candidate;
						}
					}
				}
				if (best != NONE)
				{
					word text[k_engine_text_capacity];
					text[0] = 0;
					game_engine_score_to_text(best_score, text);
					unicode_string_copy(display->rival_text, text, k_hud_score_text_capacity);
					display->rival_color = team_get_color((short)best);
					display->rival_score = best_score;
					display->leading = score > best_score;
					display->rival = true;
				}
				else
				{
					display->rival = false;
					display->leading = true;
				}
				// The local team score uses the rules of game_engine_score_to_text inline.
				{
					word text[k_engine_text_capacity];
					text[0] = 0;
					long mode = g_current_game->engine_index;
					if (mode >= _match_engine_oddball && (mode <= _match_engine_king_of_the_hill || mode == _match_engine_territories))
						game_engine_format_time(score, text);
					else
						unicode_string_format(text, (word const *)L"%d", score);
					unicode_string_copy(display->score_text, text, k_hud_score_text_capacity);
				}
				display->score = score;
				display->color = team_get_color(player->team);
			}
			else
			{
				// Use the leading remaining opponent and their primary color.
				// Player rows use the same column numbers as team rows, with a longer stride.
				long score_column = rounds ? k_rounds_won_field : k_round_score_field;
				long score = ((short *)&stats->players[player_index & k_player_slot_mask])[score_column];
				long best = NONE;
				long best_score = k_lowest_display_score;
				display->player_index = player_index;
				s_engine_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.player_slot = NONE;
				iterator.player_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					if (iterator.player_index != player_index)
					{
						long candidate = ((short *)&stats->players[iterator.player_index & k_player_slot_mask])[score_column];
						if (candidate > best_score)
						{
							best = iterator.player_index;
							best_score = candidate;
						}
					}
				}
				// A tie leaves the local player without the lead.
				if (best != NONE)
				{
					word text[k_engine_text_capacity];
					text[0] = 0;
					s_engine_player *other = engine_player_get(best);
					game_engine_score_to_text(best_score, text);
					unicode_string_copy(display->rival_text, text, k_hud_score_text_capacity);
					color3f colors[k_appearance_colors];
					player_get_appearance_colors(display->teams ? other->team : NONE, false, &other->appearance, colors);
					display->rival_color = colors[0];
					display->rival_score = best_score;
					display->rival_index = best;
					display->leading = score > best_score;
					display->rival = true;
				}
				else
				{
					display->rival = false;
					display->leading = true;
				}
				// Show the local score in the player's primary color.
				{
					word text[k_engine_text_capacity];
					text[0] = 0;
					game_engine_score_to_text(score, text);
					unicode_string_copy(display->score_text, text, k_hud_score_text_capacity);
				}
				display->score = score;
				color3f colors[k_appearance_colors];
				player_get_appearance_colors(display->teams ? player->team : NONE, false, &player->appearance, colors);
				display->color = colors[0];
			}

			// With no score limit, scale the bar to the higher score, with a minimum of 1.
			if (!rounds && display->limit == 0)
			{
				display->limit = FLOOR(MAX(display->rival_score, display->score), 1);
			}
			if (g_current_game->engine_index == _match_engine_territories)
			{
				// Only territories with markers get bars. The mask includes players who have not left.
				s_score_zone_view *zones = (s_score_zone_view *)g_multiplayer_match_state;
				dword present = 0;
				display->zone_count = 0;
				s_engine_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.player_slot = NONE;
				iterator.player_index = NONE;
				while (player_iterator_next((long *)&iterator))
					present |= 1 << (short)iterator.player_index;
				for (long zone = 0; zone < zones->count; zone++)
				{
					if (zones->marker_indices[zone] != NONE)
					{
						long holder = zones->holders[zone];
						byte progress = 0;

						// The holder's bar shrinks as the furthest player approaches neutralization.
						if (holder != NONE)
						{
							s_engine_player *owner = engine_player_get(holder);
							color3f color = *g_color_rgb_gray;
							if (owner->team != NONE)
								game_engine_get_team_color(owner->team, &color);
							for (long slot = 0; slot < k_variant_player_limit; slot++)
								if (((word)present & (1 << slot)) && zones->players[slot].zone == zone && progress <= zones->players[slot].progress)
									progress = zones->players[slot].progress;
							display->zone_colors[display->zone_count] = pack_color3f(&color);
							display->zone_progress[display->zone_count] = 1.0f - (real)progress * (1.0f / k_zone_progress_maximum);
						}
						else
						{
							// The highest positive capture progress sets the bar and team color, or gray
							// without a team. The lowest slot wins ties. No progress clears both fields.
							long best = NONE;
							for (long slot = 0; slot < k_variant_player_limit; slot++)
								if (((word)present & (1 << slot)) && zones->players[slot].zone == zone && zones->players[slot].progress > progress)
								{
									best = slot;
									progress = zones->players[slot].progress;
								}
							if (best != NONE)
							{
								s_engine_player *capturing_player = 0;
								if (best >= 0 && best < g_player_records->high_water_index)
								{
									s_engine_player *entry = (s_engine_player *)(g_player_records->data + g_player_records->size * best);
									if (entry->salt)
										capturing_player = entry;
								}
								color3f color = *g_color_rgb_gray;
								if (capturing_player->team != NONE)
									game_engine_get_team_color(capturing_player->team, &color);
								display->zone_colors[display->zone_count] = pack_color3f(&color);
								display->zone_progress[display->zone_count] = (real)progress * (1.0f / k_zone_progress_maximum);
							}
							else
							{
								display->zone_colors[display->zone_count] = 0;
								display->zone_progress[display->zone_count] = 0.0f;
							}
						}
						display->zone_count++;
					}
				}
			}
			else
				display->zone_count = 0;
		}
		else
			result = false;
		if (player->unit_index != NONE)
		{
			short slot = unit_weapon_view_get(player->unit_index)->primary_weapon_slot;
			s_unit_weapon_view *unit = unit_weapon_view_get(player->unit_index);
			long weapon = slot != NONE ? unit->weapon_object_indices[slot] : NONE;
			if (game_engine_is_assault_bomb(weapon))
			{
				// This bar also shows progress toward neutralizing or capturing a territory.
				real charge = assault_bomb_charge_fraction(weapon);
				if (charge > 0.0f)
				{
					display->charge = true;
					display->charge_fraction = charge;
				}
			}
			else if (g_current_game->engine_index == _match_engine_territories)
			{
				s_player_zone_progress *progress = &((s_score_zone_view *)g_multiplayer_match_state)->players[player_index & k_player_slot_mask];
				if (progress->progress && progress->zone != NONE)
				{
					display->charge = true;
					display->charge_fraction = (real)progress->progress * (1.0f / k_zone_progress_maximum);
				}
			}
		}
	}
	else
		result = false;
	return result;
}

/* A player as game_engine_update_player_timers sees it. A timer of NONE is not running. */
struct s_player_timers_view
{
	short salt;  /* The high half of the player index changes when a slot is reused. */
	word flags;
	byte unknown04[0x24 - 4];
	long controller_index;
	short local_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x170 - 0x30];
	long respawn_seconds;
	byte unknown174[0x194 - 0x174];
	long spawn_protection_ticks;
	byte unknown198[0x1a6 - 0x198];
	char seat_ticks;
	char dead_ticks;
	char alive_ticks;
	byte unknown1a9[0x1b0 - 0x1a9];
	long betrayer_player_index;
	byte unknown1b4[0x218 - 0x1b4];
	short spawn_count;
};

CHECK_OFFSET(s_player_timers_view, controller_index, offsetof(s_player_datum, controller_index));

// Updates one player's timers and opens the scoreboard on input, after a shared delay outside
// active play or when the displayed respawn delay falls to one second or less and the checks
// below pass. A betrayal prompt takes priority.
// @retail 0x15bb20
void __stdcall game_engine_update_player_timers(long player_index)
{
	long player_slot = player_index & k_player_slot_mask;
	s_player_timers_view *player = (s_player_timers_view *)engine_player_get(player_index);

	// Count down spawn protection every tick. At each whole second of game time during
	// active play, ask the results recorder to credit a second to a player with a unit.
	// Distributed clients skip the credit. The recorder ignores it when disabled or locked.
	if (player->spawn_protection_ticks > 0)
		--player->spawn_protection_ticks;
	if (g_current_game->simulation_mode != _simulation_distributed_client && player->unit_index != NONE && game_engine_is_round_active() &&
		g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
		game_results_add_statistic(player_slot, NONE, _game_statistic_seconds_alive, 1);

	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)engine_object_get(unit_index);

		// The first seated tick with no timer starts it. Changing seats directly does not restart it.
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			if (player->seat_ticks == NONE)
				player->seat_ticks = (char)(g_game_time_globals->ticks_per_second * k_seat_delay_seconds);
			else if (player->seat_ticks > 0)
				--player->seat_ticks;
		}
		else
			player->seat_ticks = NONE;
	}
	if (player->unit_index != NONE)
	{
		// Detect the first tick of a new life. All machines except distributed clients clear the previous betrayer.
		if (player->dead_ticks != NONE && g_current_game->simulation_mode == _simulation_distributed_client)
			++player->spawn_count;
		player->dead_ticks = NONE;
		if (player->alive_ticks == NONE)
		{
			player->alive_ticks = 0;
			if (g_current_game->simulation_mode != _simulation_distributed_client)
			{
				player->betrayer_player_index = NONE;
				game_engine_player_mark_changed((short)player_index, k_player_update_betrayer_flag);
			}
		}
		else if (player->alive_ticks < k_alive_timer_limit)
			++player->alive_ticks;
	}
	else
	{
		if (player->dead_ticks == NONE)
			player->dead_ticks = (char)g_game_time_globals->ticks_per_second;
		else if (player->dead_ticks > 0)
			--player->dead_ticks;
		player->alive_ticks = NONE;
	}

	if (player->local_index != NONE && player->controller_index != NONE)
	{
		// Before and after play, each local controller advances one shared count. It takes as many
		// updates as there are ticks in a second.
		s_input_controller_sample *input = NULL;
		short controller = (short)player->controller_index;
		if (g_input_globals.gamepads[controller] != 0)
			input = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[controller];
		long ticks = g_game_time_globals->ticks_per_second;
		long minimum_time = ticks * k_scoreboard_delay_seconds;
		bool scoreboard_button_down = input && input->button_frames_down[k_scoreboard_button] != 0;
		if (!game_engine_is_round_active())
		{
			long elapsed = (long)g_game_engine_local_state.round_end_updates + 1;
			g_game_engine_local_state.round_end_updates = (byte)(elapsed > ticks ? ticks : elapsed);
		}
		else
			g_game_engine_local_state.round_end_updates = 0;

		// A betrayal prompt overrides the button, the shared delay and the respawn check.
		// After three seconds of game time, a connected player without a unit qualifies at one
		// displayed second or less if neither a hold nor a life limit blocks the return.
		if ((scoreboard_button_down || g_game_engine_local_state.round_end_updates == ticks ||
			(player->unit_index == NONE &&
				player->respawn_seconds <= k_show_scoreboard_before_spawn_seconds &&
				!(player->flags & k_player_respawn_hold_flag) &&
				!player_is_out_of_lives(player_index) &&
				g_game_time_globals->game_time > minimum_time &&
				(player->flags & k_player_connected_flag))) &&
			!game_engine_has_betrayal_prompt(player_index, &player_index))
		{
			long maximum = real_to_long((real)g_game_time_globals->ticks_per_second * k_scoreboard_open_seconds);
			g_game_engine_local_state.scoreboard_open_ticks[player->local_index] = (byte)((long)g_game_engine_local_state.scoreboard_open_ticks[player->local_index] + 1 > maximum
				? maximum : (long)g_game_engine_local_state.scoreboard_open_ticks[player->local_index] + 1);
			if (input)
			{
				// Scale stick travel to a scroll speed independent of the tick rate.
				short delta = input->thumbsticks[k_scoreboard_scroll_axis];
				real change = (real)(-delta);
				change *= k_scroll_axis_scale;
				real scale = k_scroll_pixels_per_second / (real)g_game_time_globals->ticks_per_second;
				change *= scale;
				g_game_engine_local_state.scoreboard_scroll[player->local_index] += change;
			}
		}
		else
		{
			g_game_engine_local_state.scoreboard_open_ticks[player->local_index] = (byte)((long)g_game_engine_local_state.scoreboard_open_ticks[player->local_index] - 1 > 0
				? (long)g_game_engine_local_state.scoreboard_open_ticks[player->local_index] - 1 : 0);
		}
	}
}

// Returns how many teams rank above a team, by the round or by the whole game once the finish countdown starts.
// The rank is halved because game_engine_get_team_rank returns twice the number ahead, plus one for a tie.
// @retail 0x158e90
long game_engine_rank_team(long team)
{
	bool use_totals = g_current_game->finish_countdown_started;
	return game_engine_get_team_rank(team, use_totals != 0) / 2;
}

// Returns true if all participating teams rank first, even if none participated or all players left.
// @retail 0x158eb0
bool game_engine_teams_are_all_tied()
{
	bool result = true;
	for (long team = 0; team < k_variant_team_limit; ++team)
	{
		if (engine_team_has_participated(team) && game_engine_rank_team(team) > 0)
		{
			result = false;
			break;
		}
	}
	return result;
}

// Returns true if all remaining players rank first or none remain. One player alone gives false.
// Every remaining player is tested. Rank counts opponents with teams even if they have left.
// @retail 0x158f50
bool game_engine_players_are_all_tied()
{
	long count = 0;
	bool result = true;
	s_engine_player_iterator iterator;
	iterator.data = g_player_records;
	iterator.player_slot = NONE;
	iterator.player_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		++count;
		bool use_totals = g_current_game->finish_countdown_started;
		if (game_engine_get_player_rank(iterator.player_index, NONE, use_totals != 0) / 2 > 0)
		{
			result = false;
			break;
		}
	}
	if (count == 1)
		result = false;
	return result;
}

// Sets starting grenades and gives the unit weapons only if a scenario rule matches the game type.
// The limit is two grenades of each kind, or one if the game starts with at least nine players.
// @retail 0x15e970
void game_engine_give_starting_equipment(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)engine_object_get(unit_index);
	long grenade_0_limit, grenade_1_limit;
	if (game_engine_multiplayer_state()->flags & k_at_least_nine_players)
	{
		grenade_0_limit = k_large_game_grenade_limit;
		grenade_1_limit = grenade_0_limit;
	}
	else
	{
		grenade_0_limit = k_default_grenade_limit;
		grenade_1_limit = grenade_0_limit;
	}
	long grenade_0_count = grenade_0_limit;
	long grenade_1_count = 0;
	unit_give_starting_weapons(unit_index, &grenade_0_count, &grenade_1_count);
	if (!((bool)((g_current_game->rule_flags >> _variant_starting_grenades_bit) & 1)))
		grenade_1_count = grenade_0_count = 0;
	// A set that allows only one type converts the other supply before applying the limit.
	switch (g_current_game->map_pickup_palette)
	{
	case _weapon_set_plasma_pistol_and_slots_7_8:
	case _weapon_set_slots_6_to_15:
		grenade_1_count += grenade_0_count;
		grenade_0_count = 0;
		break;
	case _weapon_set_slots_0_to_5:
		grenade_0_count += grenade_1_count;
		grenade_1_count = 0;
		break;
	}
	if (grenade_0_count > grenade_0_limit)
		grenade_0_count = grenade_0_limit;
	if (grenade_1_count > grenade_1_limit)
		grenade_1_count = grenade_1_limit;
	unit->grenade_counts[0] = (byte)grenade_0_count;
	unit->grenade_counts[1] = (byte)grenade_1_count;
	engine_object_mark_dirty(unit_index, k_unit_update_grenades);
}

extern long g_render_player_view_count;
/* A text of wide characters; the pointer to it is the pointer to its first character. */
class c_text_string;
#define player_name_color (g_hud_marker_style_colors[_hud_marker_style_default].rgb)
#define alternate_player_name_color (g_hud_marker_style_colors[_hud_marker_style_alternate].rgb)

enum
{
	k_split_screen_name_font = 5,
	k_fallback_name_height = 10
};

// Draws a player's name centered above a screen point.
// Scales alpha by the local user's HUD opacity when available.
// @retail 0x15e530
void __stdcall player_name_draw_label(c_text_string const *text, real alpha, point2f const *point)
{
	// A single view takes the font after the split-screen one.
	long font_index = (g_render_player_view_count <= 1) + (long)k_split_screen_name_font;
	short_rectangle2d bounds = g_render_view_storage.camera.safe_area;
	s_font_header *font = font_get(g_font_index_table[font_index]);
	long height = k_fallback_name_height;
	if (font)
		height = font->leading_height + font->descending_height + font->ascending_height;
	color3f const *rgb = &player_name_color;
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			s_engine_player const *player = engine_player_get(player_index);
			char model = player->model;
			if (player->model == _campaign_representation_alternate_hud || model == _multiplayer_representation_alternate_hud)
				rgb = &alternate_player_name_color;
		}
	}
	color4f color;
	color.rgb = *rgb;
	color.alpha = ((g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < k_player_slot_count) ? g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user] : 1.0f) * alpha;
	color4f shadow;
	// The shared black constant stores red, green and blue as the coordinates of a point.
	shadow.rgb = *(color3f const *)g_color_rgb_black;
	shadow.alpha = ((g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < k_player_slot_count) ? g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user] : 1.0f) * alpha;
	real x = point->x - g_render_view_storage.camera.left;
	real y = point->y - g_render_view_storage.camera.top;
	bounds.left = (short)(x - k_name_half_width);
	bounds.right = (short)(x + k_name_half_width);
	bounds.top = (short)(y - (short)height);
	bounds.bottom = (short)y;
	text_set_style(font_index, NONE, _text_justification_center, 0, &color, &shadow);
	text_set_color(&color);
	text_draw_string(&bounds, (word const *)text, 0, 0, 0, 1.0f, 0, 0);
	text_style_clear();
}

// Updates the clock when an engine is selected and both current and requested round states are active.
// Distributed clients do nothing. Untimed rounds count elapsed seconds. Timed rounds include adjustments
// by the game type and request the end when no ticks remain.
// @retail 0x15be20
void game_engine_update_round_clock()
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get() && globals->round_state == _match_round_active)
	{
		/* Each test reads the simulation mode separately and casts it to long to match the original's code. */
		long const &first_mode = (long)g_current_game->simulation_mode;
		if (first_mode == _simulation_distributed_client || globals->requested_round_state == _match_round_active)
		{
			long const &mode = (long)g_current_game->simulation_mode;
			if (mode != _simulation_distributed_client)
			{
				if (g_current_game->round_time_limit)
				{
					// Reading the time left can announce overtime even between warnings.
					// Scheduled warnings need a change of displayed second. They come at 30, 15 and
					// 5 minutes, then at one minute, 30 seconds and 10 seconds remaining.
					long ticks = game_engine_round_ticks_remaining(true);
					long seconds = real_truncate((real)ticks * g_game_time_globals->seconds_per_tick);
					if (seconds != game_engine_multiplayer_state()->round_time)
					{
						game_engine_multiplayer_state()->round_time = (short)seconds;
						game_engine_globals_mark_changed(k_match_update_round_clock);
						long subtype = NONE;
						if (seconds == k_warning_30_minutes)
							subtype = _match_event_thirty_minutes;
						else if (seconds == k_warning_15_minutes)
							subtype = _match_event_fifteen_minutes;
						else if (seconds == k_warning_5_minutes)
							subtype = _match_event_five_minutes;
						else if (seconds == k_warning_one_minute)
							subtype = _match_event_one_minute;
						else if (seconds == k_warning_30_seconds)
							subtype = _match_event_thirty_seconds;
						else if (seconds == k_warning_10_seconds)
							subtype = _match_event_ten_seconds;
						if (subtype != NONE)
						{
							s_event event;
							game_engine_event_initialize_inline(&event, _game_event_group_general, subtype);
							game_engine_event_send(&event);
						}
					}

					// Wait for the last tick even if the clock already shows zero.
					if (ticks <= 0)
					{
						s_event event;
						game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_time_up);
						game_engine_event_send(&event);
						game_engine_win_round(game_engine_get_sole_leader(false), 0);
					}
				}
				else
				{
					// Count elapsed time up to the clock limit even though the score bar hides the untimed clock.
					long ticks = 0 > g_game_time_globals->game_time - globals->round_start_time ? 0 :
						g_game_time_globals->game_time - globals->round_start_time;
					long seconds = real_truncate((real)ticks * g_game_time_globals->seconds_per_tick);
					if (seconds > k_variant_max_seconds)
						seconds = k_variant_max_seconds;
					if (seconds != globals->round_time)
					{
						globals->round_time = (short)seconds;
						game_engine_globals_mark_changed(k_match_update_round_clock);
					}
				}
			}
		}
	}
}

// Draws the name of a player just above the head of the player's unit, if that point is on screen.
// The head marker can come from a parent of the unit. Without one the name goes above the unit's first node.
// @retail 0x159250
void player_name_draw_above_unit(long player_index, real alpha)
{
	// The salt check skips a stale index if a different player now occupies the slot.
	s_engine_player *player = 0;
	if (player_index != NONE)
	{
		s_record_pool *players = g_player_records;
		long index = player_index & k_player_slot_mask;
		if (index < players->high_water_index)
		{
			s_engine_player *entry = (s_engine_player *)(players->data + players->size * index);
			if (entry->salt && entry->salt == (player_index >> k_record_pool_salt_shift))
				player = entry;
		}
	}
	if (player && player->unit_index != NONE)
	{
		word text[k_engine_text_capacity];
		point2f point;
		s_object_marker marker;
		object_find_markers(player->unit_index, _marker_head, &marker, 1, false);
		point3f position = marker.matrix.position;
		position.z += k_name_height_adjustment;
		real x = position.x;
		real y = position.y;
		real z = position.z;
		real scale = g_render_view_storage.projection.camera.scale;
		if (scale != 1.0f)
		{
			x = scale * x;
			y = scale * y;
			z = scale * z;
		}

		// Transform the raised label position into camera space.
		vector3f transformed;
		transformed.i = g_render_view_storage.projection.camera.world_z_axis.i * z;
		transformed.i += g_render_view_storage.projection.camera.world_x_axis.i * x;
		transformed.i += g_render_view_storage.projection.camera.world_y_axis.i * y;
		transformed.i += g_render_view_storage.projection.camera.world_origin.x;
		transformed.j = g_render_view_storage.projection.camera.world_z_axis.j * z;
		transformed.j += g_render_view_storage.projection.camera.world_x_axis.j * x;
		transformed.j += g_render_view_storage.projection.camera.world_y_axis.j * y;
		transformed.j += g_render_view_storage.projection.camera.world_origin.y;
		transformed.k = g_render_view_storage.projection.camera.world_z_axis.k * z;
		transformed.k += g_render_view_storage.projection.camera.world_x_axis.k * x;
		transformed.k += g_render_view_storage.projection.camera.world_y_axis.k * y;
		transformed.k += g_render_view_storage.projection.camera.world_origin.z;
		// The projection takes the viewport edges from s_view::bounds.
		if (render_project_point_to_screen(&g_render_view_storage.projection.camera, 0, &transformed, &point,
			(s_view const *)&g_render_view_storage.camera))
		{
			text[0] = 0;
			wcsncpy((wchar_t *)text, (wchar_t const *)player->name, k_engine_text_capacity - 1);
			text[k_engine_text_capacity - 1] = 0;
			parse_text(text);
			player_name_draw_label((c_text_string const *)text, alpha, &point);
		}
	}
}

/* Converts a map placement's yaw, pitch and roll in radians to forward and up vectors.
   The pragmas keep the call of angles_get_forward_and_up from being inlined, to match the original's code. */
#pragma inline_depth(0)
PRIVATE __forceinline void placement_angles_get_vectors(vector3f const *rotation, vector3f *forward, vector3f *up)
{
	angles_get_forward_and_up(rotation, forward, up);
}
#pragma inline_depth(255)

// Creates the item or vehicle of a map placement. The placement's collection draws one, and the game options can
// replace it or rule it out, which leaves the placement alone. The old object is unlinked without being destroyed.
// Both timers reset even if creation fails.
// @retail 0x15aad0
void game_engine_create_map_item(s_netgame_entry_state *entries, long index)
{
	s_netgame_entry_state *const *entries_reference = &entries;
	long const *index_reference = &index;
	// This selects the same placement as g_scenario->netgame_equipment[*index_reference].
	// The byte base here and in the update loop makes the compiler scale the index before adding it.
	s_scenario_netgame_equipment *placement = (s_scenario_netgame_equipment *)
		(g_scenario->netgame_equipment_data + *index_reference * sizeof(s_scenario_netgame_equipment));
	long variant = _string_id_none;
	long original_tag = NONE;
	if (placement->tag_index != NONE)
	{
		/* Both item ('itmc') and vehicle ('vehc') collections use weighted choices. */
		switch (placement->signed_group_tag)
		{
		case _tag_code_item_collection:
			original_tag = weighted_choice_random(placement->tag_index, &variant);
			break;
		case _tag_code_vehicle_collection:
			original_tag = weighted_vehicle_choice_random(placement->tag_index, &variant);
			break;
		}
	}
	long selected_tag;
	if (placement->kind >= _map_equipment_five_way_first && placement->kind <= _map_equipment_four_way_second)
		selected_tag = ((c_engine_equipment *)*entries_reference)->choose(original_tag, &variant, placement->kind);
	else if (placement->kind == _map_equipment_powerup || placement->kind == _map_equipment_grenade)
		selected_tag = game_engine_filter_item_by_options(original_tag);
	else if (placement->kind == _map_equipment_weapon)
		selected_tag = game_engine_apply_weapon_set(original_tag);
	else
		selected_tag = original_tag;
	if (selected_tag != NONE)
	{
		s_object_placement_data creation;
		object_placement_set_defaults(&creation, selected_tag, NONE, NULL);
		creation.model_variant_override = variant;
		creation.position = placement->position;
		placement_angles_get_vectors(&placement->rotation, &creation.forward, &creation.up);
		if ((*entries_reference)[*index_reference].index != NONE)
			((c_engine_equipment *)*entries_reference)->release_entry((*entries_reference)[*index_reference].index, *index_reference);
		long object_index = object_new_from_placement(&creation);
		(*entries_reference)[*index_reference].index = object_index;
		(*entries_reference)[*index_reference].respawn_time = 0;
		(*entries_reference)[*index_reference].abandoned_time = 0;
		if (object_index != NONE)
		{
			engine_object_get(object_index)->netgame_entry = (char)*index_reference;
			if ((placement->flags & k_placement_start_at_rest) && selected_tag == original_tag)
				object_set_physics_at_rest((*entries_reference)[*index_reference].index, true);
			simulation_object_create_entities((*entries_reference)[*index_reference].index);
		}
	}
}

enum
{
	_weapon_objective_none = 0,
	k_cleanup_period_ticks = 30,
	k_garbage_bit = 14,  /* s_object_common_datum::object_flags: marked for collection */
	k_cleanup_population_count = 2
};

// Clears the map for a round, freeing players' units first. Children go with their parents.
// A partial reset skips scenery, machines, controls, light fixtures, sound scenery, crates not marked for
// collection, and any object if it or its root came from a map item placement. Objects that the map places by
// other means get no such protection. Even a full reset skips an objective weapon without a map item placement
// unless it goes with a freed parent.
// Distributed clients act only on a full reset. They free unreplicated roots and their
// unreplicated children, detaching replicated children for the host.
// @retail 0x159e20
void game_engine_clear_map_for_round(void)
{
	bool clear_all = false;
	if (TEST_FIELD_BIT(engine_options()->reset_map_each_round))
		clear_all = true;
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		// Free player units before walking the other objects.
		s_engine_player_iterator players;
		players.data = g_player_records;
		players.player_slot = NONE;
		players.player_index = NONE;
		while (player_iterator_next_with_unit((long *)&players))
		{
			long unit = players.player->unit_index;
			object_prepare_for_freeing(unit, true);
			object_free_with_children(unit, true);
		}
		struct
		{
			s_object_common_datum *object;
			s_object_table_cursor iterator;
		} state;

		// Check placement links only on the object and its root.
		dword type_mask = NONE;
		if (!clear_all)
			type_mask = k_object_round_cleanup_mask;
		object_iterator_new(&state.iterator, type_mask, 0);
		while ((state.object = (s_object_common_datum *)object_advance_walk(&state.iterator)) != NULL)
		{
			s_object_common_datum *object = state.object;
			long index = state.iterator.object_index;
			long current = index;
			long root = NONE;
			while (current != NONE)
			{
				root = current;
				current = ((s_object_common_datum *)engine_object_get(current))->parent_index;
			}
			bool remove;
			if (object->map_item_index == NONE && engine_object_get(root)->netgame_entry == NONE)
			{
				switch (object->signed_object_type)
				{
				case _object_kind_weapon:
					// The original reloads the object by index even though the iterator has it.
					remove = ((s_weapon_definition *)g_tag_instances[
						engine_object_get(index)->definition_index & k_tag_index_mask].bytes)->objective_type == _weapon_objective_none;
					break;
				case _object_kind_crate:
					remove = clear_all || (bool)((object->object_flags >> k_garbage_bit) & 1);
					break;
				default:
					remove = true;
					break;
				}
			}
			else
				remove = clear_all;
			if (remove)
			{
				object_prepare_for_freeing(index, true);
				object_free_with_children(index, true);
			}
		}
	}
	else if (clear_all)
	{
		// Detach replicated children before freeing unreplicated roots.
		struct
		{
			s_object_common_datum *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, (unsigned long)k_object_all_bits_mask, 0);
		while ((state.object = (s_object_common_datum *)object_advance_walk(&state.iterator)) != NULL)
		{
			s_object_common_datum *object = state.object;
			if (object->parent_index == NONE && object->replication_entity_index == NONE)
			{
				object_prepare_for_freeing(state.iterator.object_index, true);
				object_free_with_children(state.iterator.object_index, true);
			}
		}
	}
	if (clear_all)
	{
		// Clear temporary effects and rebuild scenario objects for the new round.
		decals_delete_all_temporary();
		// All bits set makes every surface intact and enables breaking again.
		memset(g_breakable_surface_state, k_all_surfaces_intact, (long)sizeof(s_breakable_surface_state));
		contrails_delete_all();
		effects_delete_all();
		device_groups_reset();
		lights_delete_except_attachments();
		if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			sound_playbacks_stop_one_shots();
		object_placement_spawn_map_objects(false);
		lights_create_from_scenario(g_current_game->game_mode);
		object_placement_spawn_missing_bsp_objects();
	}
}

/* Cleanup times in seconds. The second value applies above eight players.
   Dead bipeds and debris expire on inactivity or age. Debris includes intact vehicles
   and crates marked for collection. Its lifetime starts at the earliest cleanup tick,
   before which it cannot expire. A body's lifetime starts at death. */
extern __declspec(align(8)) real const g_game_engine_item_lifetime_table[k_cleanup_population_count] = { 30.0f, 30.0f };
extern real const g_game_engine_corpse_inactivity_table[k_cleanup_population_count] = { 30.0f, 5.0f };
extern real const g_game_engine_corpse_lifetime_table[k_cleanup_population_count] = { 90.0f, 15.0f };
extern real const g_game_engine_debris_inactivity_table[k_cleanup_population_count] = { 15.0f, 5.0f };
extern real const g_game_engine_debris_lifetime_table[k_cleanup_population_count] = { 90.0f, 10.0f };

// Requests removal of abandoned items, bodies and debris outside distributed client mode. Bodies are
// dead bipeds. Debris includes marked crates and vehicles, even intact ones. Both expire sooner above
// eight players. An approaching player protects all items except empty ordinary weapons.
// Objective weapons require the engine's approval for removal and skip the ordinary item timer.
// @retail 0x159ac0
void game_engine_remove_abandoned_objects(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long now = g_game_time_globals->game_time;
		long cleanup_population = g_multiplayer_match_state->cleanup_population;
		struct
		{
			s_object_common_datum *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, k_object_units_items_crates_mask, 0);
		while ((state.object = (s_object_common_datum *)object_advance_walk(&state.iterator)) != NULL)
		{
			s_object_common_datum *object = state.object;
			long index = state.iterator.object_index;
			if ((index & k_object_pool_index_mask) % k_cleanup_period_ticks != g_game_time_globals->game_time % k_cleanup_period_ticks)
				continue;
			long type = object->signed_object_type;
			if ((1 << type) & k_object_item_mask)
			{
				bool has_ammunition = true;
				long objective_type = _weapon_objective_none;
				if ((1 << object->signed_object_type) & k_object_weapon_flag)
				{
					// The original reloads the object by index even though the iterator has it.
					s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[
						engine_object_get(index)->definition_index & k_tag_index_mask].bytes;
					objective_type = definition->objective_type;
					has_ammunition = weapon_has_ammunition(index);
				}

				// Carried ordinary items always stay. Other ordinary items stay while untouched on
				// the map or approached by a player, unless they are empty weapons.
				if (!objective_type)
				{
					if (object->map_item_index != NONE && !TEST_FIELD_BIT(((s_engine_object *)object)->was_picked_up) && has_ammunition)
						continue;
					if (object_has_approaching_player(index) && has_ammunition)
						continue;
					if (((s_engine_object *)object)->item_flags & k_item_carried_flag)
						continue;
					if (g_game_engine_item_lifetime_table[cleanup_population] > (real)(now - ((s_engine_object *)object)->cleanup_start_time) * g_game_time_globals->seconds_per_tick)
						continue;
				}
				else if (!g_game_engine_table[g_multiplayer_match_state->engine_index]->can_delete_objective(index) || object_has_approaching_player(index))
					continue;
			}
			else if ((1 << type) & k_object_biped_flag)
			{
				// Bodies expire on either inactivity or elapsed time since death.
				if (!TEST_FIELD_BIT(object->body_depleted))
					continue;
				if (g_game_engine_corpse_inactivity_table[cleanup_population] > (real)(now - object->last_active_time) * g_game_time_globals->seconds_per_tick &&
					g_game_engine_corpse_lifetime_table[cleanup_population] > (real)(now - ((s_unit_record *)object)->death_time) * g_game_time_globals->seconds_per_tick)
					continue;
			}
			else
			{
				// Marked vehicles and crates can expire from garbage_time onward. Age starts there and
				// inactivity starts at last_active_time.
				if (!(bool)((object->object_flags >> k_garbage_bit) & 1) || now < object->garbage_time)
					continue;
				if (g_game_engine_debris_inactivity_table[cleanup_population] > (real)(now - object->last_active_time) * g_game_time_globals->seconds_per_tick &&
					g_game_engine_debris_lifetime_table[cleanup_population] > (real)(now - object->garbage_time) * g_game_time_globals->seconds_per_tick)
					continue;
			}
			object_set_physics_at_rest(index, false);
			object_request_deletion(index);
		}
	}
}

// Records the start time on entering play. Only entry to the waiting state clears the map here.
// This declaration keeps the call out of line in the original build.
__declspec(noinline) void game_engine_on_round_state_changed(long round_state);

// Records the starting tick and resets life timers on entry to active play. King of the Hill also
// prepares the round then. Entry to the waiting state clears the map.
// @retail 0x15cba0
void game_engine_on_round_state_changed(long round_state)
{
	switch (round_state)
	{
	case _match_round_active:
		{
			s_game_engine_globals *globals = game_engine_multiplayer_state();
			globals->round_start_time = g_game_time_globals->game_time;
			game_engine_reset_player_life_timers();
			c_game_engine_interface *engine = game_engine_get();
			if (engine && g_current_game->engine_index == _match_engine_king_of_the_hill)
				engine->prepare_round();
		}
		break;
	case _match_round_waiting:
		game_engine_clear_map_for_round();
		break;
	}
}

// Prepares the clock, standings and life timers for the active engine and calls its round setup. Map
// cleanup starts with the second round. Except on distributed clients, resets respawns and adds round
// scores to match totals. On those same machines, map items restart on the first round or a full reset.
// @retail 0x157ae0
void game_engine_prepare_round(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get())
	{
		memset(&globals->previous_standings, 0, sizeof(globals->previous_standings));
		globals->round_time = g_current_game->round_time_limit_low;
		if ((short)globals->current_round_index > 0)
		{
			game_engine_clear_map_for_round();
			globals = game_engine_multiplayer_state();
		}
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			game_engine_reset_respawn_times();
			game_engine_restart_map_items(globals->netgame_entries);
			globals = game_engine_multiplayer_state();
			s_statborg *table = game_engine_statborg_inline();
			if (table)
				game_engine_accumulate_round_scores(table);
			globals->flags |= k_scores_changed;
		}
		if (g_current_game->simulation_mode != _simulation_distributed_client && g_game_results.enabled)
			g_game_results.locked = false;
		game_engine_reset_player_life_timers();
		game_engine_get()->prepare_round();
	}
}

// Counts failed structure geometry and lightmap checks for this view, including repeats. Blocks without
// section data or with negative resource data size do not count.
extern long g_geometry_cache_missing_structure_count;

// Draws player names, the black fade and the scoreboard. A draw with no recorded misses clears
// the geometry wait flag. It also clears when draws with misses outnumber the ticks in three seconds.
// The gameplay update controls the fade. A player out of play without a unit can fade back in
// even while the flag is set.
// @retail 0x159880
void game_engine_render_overlay(void)
{
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (game_engine_get())
	{
		long local_user = g_render_view_storage.view_context.local_user;
		long player_index = NONE;

		// The timeout counts draws of this view, not game ticks.
		if (local_user != NONE)
		{
			player_index = g_local_player_assignments->players_by_user[local_user];
			byte *draws = &globals->geometry_wait_draws[local_user];
			if (globals->geometry_wait_flags & (1 << local_user))
			{
				if (g_geometry_cache_missing_structure_count > 0)
				{
					long limit = engine_seconds_to_ticks(k_geometry_wait_seconds);
					++*draws;
					if (*draws > limit)
						globals->geometry_wait_flags &= ~(1 << local_user);
				}
				else
					globals->geometry_wait_flags &= ~(1 << local_user);
			}
			else
				*draws = 0;

			// Draw other players' names before the fade.
			if (player_index != NONE)
			{
				s_engine_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.player_slot = NONE;
				iterator.player_index = NONE;
				while (player_iterator_next_with_unit((long *)&iterator))
				{
					long target_index = iterator.player_index;
					if (target_index == player_index)
						continue;
					real alpha = player_name_get_opacity(player_index, target_index);
					if (alpha > 0.0f)
					{
						player_name_draw_above_unit(target_index, alpha);
					}
				}
			}
		}

		// Cover the entire local view during the fade.
		real fade = local_user == NONE ? 1.0f : game_engine_multiplayer_state()->local_fades[local_user];
		if (fade > 0.0f)
		{
			color4f color;
			color.alpha = fade;
			color.rgb = *(color3f const *)g_color_rgb_black;  // The shared constant is a point3f.
			short_rectangle2d bounds;
			bounds.left = 0;
			bounds.top = 0;
			bounds.right = (short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left);
			bounds.bottom = (short)(g_render_view_storage.camera.bottom - g_render_view_storage.camera.top);
			solid_rectangle_begin();
			solid_rectangle_draw(&bounds, &color);
		}

		// Draw the scoreboard above the fade.
		if (player_index != NONE)
		{
			real alpha = local_scoreboard_open_fraction(local_user);
			real intensity = alpha;
			if (intensity < 0.0f)
				intensity = 0.0f;
			else if (intensity > 1.0f)
				intensity = 1.0f;
			if (intensity > 0.0f)
			{
				real power = pow(intensity, k_label_fade_exponent);
				game_engine_scoreboard_draw(player_index, power);
			}
		}
	}
}

// Checks each map placement once a second and respawns items and vehicles as the game rules allow.
// Delays replacement by another second if it would destroy an occupied vehicle or one near a player.
// Does nothing on distributed clients.
// @retail 0x15ae70
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries)
{
	if (g_current_game->simulation_mode == _simulation_distributed_client)
		return;
	s_multiplayer_globals *globals_tag = (s_multiplayer_globals *)g_tag_instances[
		g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
	s_map_item_constants *constants = globals_tag->data->constants;
	s_loaded_scenario *scenario = g_scenario;
	long ticks_per_second = g_game_time_globals->ticks_per_second;
	for (short i = 0; i < scenario->netgame_equipment_count; ++i)
	{
		// This is &scenario->netgame_equipment[i]. The byte base keeps the compiler's multiply before the addition.
		s_scenario_netgame_equipment *placement = (s_scenario_netgame_equipment *)
			(scenario->netgame_equipment_data + i * sizeof(s_scenario_netgame_equipment));

		// Spread placement checks over the ticks of a second.
		if (i % ticks_per_second != g_game_time_globals->game_time % ticks_per_second)
			continue;
		long type = NONE;
		c_game_engine_interface *engine = game_engine_get();
		if (engine)
			type = engine->get_type();
		if (game_engine_type_list_find(type, k_placement_game_type_count, placement->game_types) == NONE)
			continue;
		long index = entries[i].index;
		s_engine_object *object = NULL;
		if (index != NONE)
		{
			object = engine_object_get(index);
			if (object->type == _object_kind_vehicle && placement->abandonment_seconds && g_current_game->vehicle_respawn_rate != _respawn_rate_never)
			{
				// Count consecutive seconds empty, away from spawn and clear of all players' units.
				bool reset_abandonment = unit_has_seat_occupant(index);
				if (!reset_abandonment)
				{
					vector3f displacement;
					vector3d_from_points3d(&object->bounds_center, &placement->position, &displacement);
					real distance_squared = dot3f(&displacement, &displacement);
					if (distance_squared > k_vehicle_abandonment_distance_squared)
						reset_abandonment = players_any_near_point(&object->bounds_center, constants->vehicle_protection_radius);
					else
						reset_abandonment = true;
				}
				if (!reset_abandonment)
					++entries[i].abandoned_time;
				else
					entries[i].abandoned_time = 0;
				if (entries[i].abandoned_time > placement->abandonment_seconds)
					entries[i].respawn_time = k_one_placement_check_remaining;
			}
		}

		// An empty placement or a matching respawn condition can start the timer unless the rate
		// disables it.
		if (entries[i].respawn_time == 0)
		{
			bool schedule;
			if (entries[i].index == NONE)
				schedule = true;
			else
			{
				schedule = false;
				switch (placement->respawn_condition)
				{
				case _respawn_condition_after_destruction:
					if (TEST_FIELD_BIT(object->body_depleted))
						schedule = true;
					break;
				case _respawn_condition_after_pickup_or_move:
					if (((1 << object->type) & k_object_item_mask) && (TEST_FIELD_BIT(object->is_carried) || TEST_FIELD_BIT(object->is_stowed)))
						schedule = true;
					else
					{
						vector3f displacement;
						vector3d_from_points3d(&placement->position, &object->bounds_center, &displacement);
						real distance_squared = dot3f(&displacement, &displacement);
						schedule = distance_squared > k_item_moved_distance_squared;
					}
					break;
				}
			}
			if (schedule)
			{
				// Apply the speed selected for weapons or vehicles.
				long delay = game_engine_get_item_spawn_time(i);
				signed char kind = placement->signed_kind;
				if (kind == _map_equipment_weapon)
				{
					switch (g_current_game->weapon_respawn_rate)
					{
					case _respawn_rate_never:
						delay = NONE;
						break;
					case _respawn_rate_half_time:
						delay >>= 1;
						break;
					case _respawn_rate_double_time:
						delay <<= 1;
						break;
					}
				}
				else if (kind >= _map_equipment_five_way_first && kind <= _map_equipment_four_way_second)
				{
					switch (g_current_game->vehicle_respawn_rate)
					{
					case _respawn_rate_never:
						delay = NONE;
						break;
					case _respawn_rate_half_time:
						delay >>= 1;
						break;
					case _respawn_rate_double_time:
						delay <<= 1;
						break;
					}
				}
				entries[i].respawn_time = (short)delay;
			}
		}

		// This check counts even if it just started the timer, so an abandoned vehicle can
		// respawn now. An occupied vehicle or a player nearby can delay replacement.
		short countdown = entries[i].respawn_time;
		if (countdown > 0)
		{
			--countdown;
			entries[i].respawn_time = countdown;
			if (countdown == 0)
			{
				if (entries[i].index != NONE && (placement->flags & k_placement_destroy_previous) && object->type != _object_kind_weapon)
				{
					if (object->type == _object_kind_vehicle && (unit_has_seat_occupant(entries[i].index) || players_any_near_point(&object->bounds_center, constants->vehicle_protection_radius)))
					{
						entries[i].respawn_time = k_one_placement_check_remaining;
						continue;
					}
					damage_destroy_object(entries[i].index);
				}
				/* The volatile read reloads the pointer to the match's entries even if nothing was destroyed. */
				game_engine_create_map_item((*(s_netgame_entry_state *const volatile *)&entries), i);
			}
		}
	}
}

long entity_table_new_entity(c_simulation_entity_database *table, long entity_type);

// Starts the first round with local views black. The distributed host registers the scores,
// every player slot and, if supported, the game type with the simulation so other machines receive changes.
// @retail 0x158530
void game_engine_start_game(void)
{
	if (game_engine_get())
	{
		if (g_current_game->simulation_mode != _simulation_distributed_client)
			game_engine_prepare_round();
		s_game_engine_globals *globals = game_engine_multiplayer_state();
		for (long user = local_player_next_inline(NONE); user != NONE; user = local_player_next_inline(user))
		{
			globals->local_fades[user] = 1.0f;
			globals->geometry_wait_flags |= (byte)(1 << user);
		}
		globals->round_state = _match_round_active;
		globals->requested_round_state = _match_round_active;
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			game_engine_on_round_state_changed(_match_round_active);
		c_game_engine_interface *engine = game_engine_get();
		if (engine)
		{
			// Register any state specific to this game type.
			long entity_type = engine->get_simulation_entity_type();
			if (entity_type != NONE)
			{
				long handle = simulation_entity_new(entity_type, NONE);
				if (handle != NONE)
				{
					c_simulation_entity_database *entry_table =
						&((c_simulation_world_state *)g_simulation_shared_game)->distribution->entity_store;
					game_engine_multiplayer_state()->globals_entity_index = handle;
					entry_table->capture_from_game(handle);
				}
			}
		}

		// Only the distributed authority publishes the score table.
		long mode = ((c_simulation_world_state *)g_simulation_shared_game)->role;
		if ((mode == _world_distributed_authority || mode == _world_distributed_client) &&
			mode != _world_synchronous_client && mode != _world_distributed_client)
		{
			c_simulation_entity_database *table =
				&((c_simulation_world_state *)g_simulation_shared_game)->distribution->entity_store;
			long handle = entity_table_new_entity(table, _simulation_entity_statborg);
			if (handle != NONE)
			{
				table->entries[handle & k_entity_index_mask].object_index = NONE;
				c_simulation_entity_database *entry_table =
					&((c_simulation_world_state *)g_simulation_shared_game)->distribution->entity_store;
				game_engine_multiplayer_state()->statborg_entity_index = handle;
				entry_table->capture_from_game(handle);
			}
		}
		for (long i = 0; i < k_variant_player_limit; ++i)
		{
			// Reserve a player entity even for slots that are still empty.
			c_simulation_world_state *state_object = (c_simulation_world_state *)g_simulation_shared_game;
			mode = state_object->role;
			if ((mode == _world_distributed_authority || mode == _world_distributed_client) &&
				mode != _world_synchronous_client && mode != _world_distributed_client)
			{
				c_simulation_entity_database *table = &state_object->distribution->entity_store;
				long handle = entity_table_new_entity(table, _simulation_entity_game_engine_player);
				if (handle != NONE)
				{
					table->entries[handle & k_entity_index_mask].object_index = NONE;
					table = &state_object->distribution->entity_store;
					game_engine_multiplayer_state()->player_entity_indices[(short)i] = handle;
					s_simulation_entity *entry = &table->entries[handle & k_entity_index_mask];
					c_simulation_entity_definition *definition = table->definitions->definitions[entry->entity_type];
					definition->capture_creation_data(entry, entry->creation_data_size, entry->creation_data);
					definition->initialize_state(entry->creation_data_size, (long)entry->creation_data, entry->state_size, entry->state);
					entry->has_game_entity = true;
					entry->dirty_fields = (1 << definition->get_update_field_count()) - 1;
				}
			}
		}
		game_engine_get()->on_game_started();
		game_engine_set_player_count_flags();
	}
}
