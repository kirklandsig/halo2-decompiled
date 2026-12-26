// @flags /O2 /arch:SSE /Gr
/* The scoreboard of a multiplayer match: it lays out the title, the rows of the teams and the rows of the
   players, and draws them. The file also has smaller parts of the multiplayer rules, such as the activity
   that a player's marker shows, the prompt after a betrayal, who talks on the voice chat, and the round
   clock. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "player_update_fields.h"
#include "player_datum.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_engine_interface.h"
#include <string.h>
#include "game_engine_scoreboard.h"
#include "render_device.h"
#include "ctf_assault.h"
#include "localized_string_tables.h"
#include "unicode_string_format.h"
#include "simulation_entity_create.h"
#include "record_pool.h"
#include "player_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "player_control_view.h"
#include "network_session_host_and_peers.h"
#include "items.h"
#include "user_interface_text_parser.h"
#include "unicode_characters.h"
#include "game_engine_state_queries.h"
#include "simulation_world_and_updates.h"
#include "game_engine_respawn_rules.h"
#include "game_engine_standings.h"
#include "frustum_projection.h"
#include "text_layout.h"
#include "shader_external_vector.h"
#include "game_engine_events.h"
#include "data_array.h"
#include "text_drawing_buffer.h"
#include "render_view_records.h"
#include "player_team_colors.h"
#include "font_loading.h"
#include "game_engine_shared_rules.h"
#include "game_variant_validation.h"
#include "game_loop.h"
#include "player_slots.h"
#include "network_voice.h"
#include "simulation_view_records.h"
#include "weapon_definition.h"
#include "object_datum.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

enum
{
	k_session_simulation_synchronous = 1,
	k_session_simulation_distributed = 2,
	k_bomb_objective = 1,
	k_seconds_per_minute = 60,
	k_last_single_digit = 9,
	k_no_marker_activity = 0,
	k_marker_activity_changed = 4,
	k_betrayal_prompt_started = 0x1000,
	k_betrayal_prompt_seconds = 10,
	k_minimum_talking_ticks = 4,
	k_talking_ticks_limit = 0x7fff,
	k_round_clock_adjustment_event = 0x25,
	k_boot_player_event = 0x26
};

#define k_marker_activity_seconds 0.5f
#define k_approach_distance_squared 100.0f
#define k_approach_speed_squared 2.25f
#define k_approach_angle_radians 0.2617994f
#define k_name_fade_full 256.0f
#define k_name_switch_seconds 0.25f

__forceinline s_player_datum *score_player_get(long player_index)
{
	s_player_datum *result = NULL;
	if (player_index != NONE)
	{
		result = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
	}
	return result;
}

// Tells whether the HUD of a player may be drawn: until the scoreboard, which opens in a quarter of a second,
// is fully open.
// @retail 0x161b60
bool game_engine_can_draw_hud(long player_index)
{
	c_game_engine_interface *engine = game_engine_get();
	bool result = true;

	if (engine && player_index != NONE)
	{
		s_player_datum *player = score_player_get(player_index);
		short user_index = player->user_index;

		if (user_index != NONE)
		{
			real fraction = (real)g_game_engine_local_state.timers[user_index] * g_game_time_globals->seconds_per_tick * k_scoreboard_open_rate;

			if (PIN(fraction, 0.0f, 1.0f) >= 1.0f)
			{
				result = false;
			}
		}
	}
	return result;
}

/* The session code passes the start of the variant header. */
struct s_game_variant_type_view
{
	byte unknown00[0x44];
	long type;
};

// The lobby and matchmaking select distributed simulation for the supported multiplayer game types.
// @retail 0x161c90
long game_variant_get_session_kind(s_game_variant_type_view const *variant)
{
	long result = k_session_simulation_synchronous;

	switch (variant->type)
	{
	case _match_engine_capture_the_flag:
	case _match_engine_slayer:
	case _match_engine_oddball:
	case _match_engine_king_of_the_hill:
	case _match_engine_juggernaut:
	case _match_engine_territories:
	case _match_engine_assault:
		result = k_session_simulation_distributed;
		break;
	default:
		break;
	}
	return result;
}

/* the multiplayer globals tag and the part of it that has the string list */
struct s_score_header_strings
{
	byte unknown00[0x1c];
	long string_list_index;
};

struct s_score_header_tag
{
	long count;
	s_score_header_strings *elements;
};

PRIVATE __forceinline s_score_header_tag *scoreboard_tag_lookup(long tag_index)
{
	return (s_score_header_tag *)g_tag_instances[tag_index & 0xffff].bytes;
}

PRIVATE __forceinline s_score_header_strings *score_header_strings_get(s_score_header_tag *tag, long index)
{
	return &tag->elements[index];
}

// Copies a string of the multiplayer globals; the buffer stays as it is if they have no string list.
// @retail 0x161ef0
void game_engine_get_localized_text(long string_handle, word *buffer)
{
	s_tag_header_globals *globals = g_globals_tag;

	if (globals && globals->index != NONE)
	{
		s_score_header_tag *tag = scoreboard_tag_lookup(globals->index);
		s_score_header_strings *entry = score_header_strings_get(tag, 0);

		if (entry->string_list_index != NONE)
		{
			localized_text_copy(entry->string_list_index, string_handle, buffer);
		}
	}
}

// Forgets the simulation entities of the match, its statistics and its sixteen players. This happens when
// loading a saved copy turns a network game into a local one.
// @retail 0x162420
void game_engine_clear_simulation_entities(void)
{
	long i;

	g_multiplayer_match_state->globals_entity_index = NONE;
	g_multiplayer_match_state->statborg_entity_index = NONE;
	for (i = 0; i < k_variant_player_limit; i++)
	{
		g_multiplayer_match_state->slots[i] = NONE;
	}
}

// Tells whether an object is the bomb of an Assault game (game type 9).
// @retail 0x162b10
bool game_engine_is_assault_bomb(long object_index)
{
	bool result = false;

	if (g_current_game->engine_index == _match_engine_assault && object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

		if (definition->objective_type == k_bomb_objective)
		{
			result = true;
		}
	}
	return result;
}

// Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault.
// @retail 0x162b70
real assault_bomb_get_arming_progress(long object_index)
{
	if (g_current_game->engine_index == _match_engine_assault)
	{
		return assault_bomb_charge_fraction(object_index);
	}
	return 0.0f;
}

// Checks whether a local user's view is held black while level geometry loads. The timeout counts
// draws of this view, with a limit equal to three seconds' worth of game ticks.
// @retail 0x163040
bool game_engine_is_blackout_held(long user_index)
{
	bool result = false;

	if (game_engine_get())
	{
		result = (g_multiplayer_match_state->fade_flags & (1 << user_index)) != 0;
	}
	return result;
}

// @retail 0x1630b0
void array_fill_sixteen_longs(long *values, long value)
{
	long i;

	for (i = 0; i < k_variant_player_limit; i++)
	{
		values[i] = value;
	}
}

// Writes a time as minutes and seconds, with a space in place of 0 minutes.
// @retail 0x161be0
void game_engine_format_time(long seconds, word *text)
{
	word minutes_text[k_engine_text_capacity];
	word seconds_text[k_engine_text_capacity];
	long minutes = seconds / k_seconds_per_minute;
	long remainder = seconds - minutes * k_seconds_per_minute;

	minutes_text[0] = 0;
	seconds_text[0] = 0;
	if (minutes == 0)
	{
		unicode_string_format(minutes_text, (const word *)L" ");
	}
	else
	{
		unicode_string_format(minutes_text, (const word *)L"%d", minutes);
	}
	if (remainder <= k_last_single_digit)
	{
		unicode_string_format(seconds_text, (const word *)L"0%d", remainder);
	}
	else
	{
		unicode_string_format(seconds_text, (const word *)L"%d", remainder);
	}
	unicode_string_format(text, (const word *)L"%s:%s", minutes_text, seconds_text);
}

static inline s_player_datum *game_engine_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_datum));
}

/* The marker countdown uses signed ticks here. Replication stores the same two fields as words.
   The next activity takes over when the current one expires. */
struct s_game_engine_player_info
{
	bool has_death_marker;
	byte unknown01[3];
	point3f death_position;
	short death_marker_duration_ticks;
	short death_marker_remaining_ticks;
	char waypoint_action;
	byte state_ticks;
	char next_state;
	byte unknown17;
};

CHECK_SIZE(s_game_engine_player_info, 0x18);
CHECK_OFFSET(s_game_engine_player_info, waypoint_action, 0x14);

// All machines count down the death marker. Distributed clients receive the current activity from
// the host. Elsewhere, the queued activity takes over for half a second when the current one expires.
// @retail 0x162a30
void player_marker_update(long player_index)
{
	long index = player_index & 0xffff;
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = info->waypoint_action;

		if (info->state_ticks != 0 && --info->state_ticks == 0)
		{
			if (info->next_state != k_no_marker_activity)
			{
				info->waypoint_action = info->next_state;
				info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
				info->next_state = k_no_marker_activity;
			}
			else
			{
				info->waypoint_action = k_no_marker_activity;
				info->state_ticks = 0;
			}
		}
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_marker_activity_changed);
			}
		}
	}
	if (info->death_marker_duration_ticks != 0)
	{
		long time = info->death_marker_remaining_ticks - 1;

		time = time > 0 ? time : 0;
		info->death_marker_remaining_ticks = (short)time;
		if ((short)time == 0)
		{
			info->has_death_marker = false;
			info->death_marker_duration_ticks = 0;
			info->death_marker_remaining_ticks = 0;
		}
	}
}

// Keeps the teammate who betrayed a player, for the prompt, and tells the clients. Only the first one counts
// until the player lives again.
// @retail 0x162bf0
void game_engine_record_betrayer(long player_index, long betrayer_player_index)
{
	s_player_datum *player = game_engine_player_get(player_index);

	if (player->betrayer_player_index == NONE)
	{
		player->betrayer_player_index = betrayer_player_index;
		if (game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)player_index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_player_update_betrayer_flag);
			}
		}
	}
}

// The prompt expires after ten seconds. Keep its start time until the victim respawns
// or the betrayer no longer qualifies, so the prompt cannot restart on the next tick.
// @retail 0x162c50
bool game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index)
{
	bool result = false;
	s_player_datum *player = game_engine_player_get(player_index);

	if (player->unit_index == NONE)
	{
		long betrayer_index = player->betrayer_player_index;

		if (betrayer_index != NONE)
		{
			s_player_datum *betrayer = (s_player_datum *)record_pool_lookup(g_player_records, betrayer_index);

			if (betrayer && betrayer->has_reached_betrayal_limit &&
				betrayer->user_index == NONE && !(betrayer->flags_word & k_player_has_left_flag))
			{
				long ticks = g_game_time_globals->ticks_per_second * k_betrayal_prompt_seconds;

				if (!(player->flags_word & k_betrayal_prompt_started))
				{
					player->flags_word |= k_betrayal_prompt_started;
					player->betrayal_prompt_start_time = g_game_time_globals->game_time;
				}
				if (g_game_time_globals->game_time - player->betrayal_prompt_start_time < ticks)
				{
					*betrayer_player_index = betrayer_index;
					result = true;
				}
				goto done;
			}
		}
	}
	player->flags_word &= ~k_betrayal_prompt_started;
	player->betrayal_prompt_start_time = 0;
done:
	return result;
}

// Returns the player with the shortest uninterrupted run of audible speech for this local user.
// Only runs of 4 through 32766 ticks qualify. Returns NONE if no player qualifies.
// @retail 0x162fd0
long voice_get_recent_talker(long user_index)
{
	s_data_datum_iterator iterator;
	long result = NONE;
	short shortest_run = k_talking_ticks_limit;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long talking_ticks = g_game_engine_local_state.talking_frames[user_index][iterator.datum_index & 0xffff];

		if (talking_ticks >= k_minimum_talking_ticks && talking_ticks < shortest_run)
		{
			shortest_run = (short)talking_ticks;
			result = iterator.datum_index;
		}
	}
	return result;
}

static inline bool voice_listener_has_talker_route(long listener_index, long talker_index)
{
	dword speaker_mask = 0;

	if (g_voice_routing.settings.initialized)
		speaker_mask = g_voice_routing.settings.speaker_talker_masks[listener_index];

	dword heard = 0;

	if (g_voice_routing.settings.initialized)
		heard = g_voice_routing.settings.headset_talker_masks[listener_index];
	return ((speaker_mask | heard) & (1 << talker_index)) != 0;
}

static inline bool voice_is_talker_audible(long listener_index, long talker_index)
{
	if (!g_voice_globals.initialized || !g_voice_xhv.initialized)
		return false;
	if (!voice_player_is_speaking(talker_index))
		return false;
	return voice_listener_has_talker_route(listener_index, talker_index);
}

/* Counts for each local user the ticks in a row that each player of another machine has been heard talking.
   The counts of silent players and of users without a player go back to 0. */
// @retail 0x162de0
void voice_update_talking_frames(void)
{
	struct
	{
		dword talking;
		dword users;
		s_data_datum_iterator iterator;
	} state;
	long user_index;

	state.users = 0;

	for (user_index = local_player_next_inline(NONE); user_index != NONE; user_index = local_player_next_inline(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_local_player_assignments->entries[user_index];

			if (player_index != NONE)
			{
				long other_index;

				state.iterator.index = NONE;
				state.iterator.datum_index = NONE;
				state.talking = 0;
				state.iterator.data = g_player_records;
				while (player_iterator_next((long *)&state.iterator))
				{
					long talker = state.iterator.datum_index;

					if (talker != player_index && ((s_player_datum *)state.iterator.datum)->user_index == NONE)
					{
						if (voice_is_talker_audible(player_index & 0xffff, talker & 0xffff))
						{
							g_game_engine_local_state.talking_frames[user_index][talker & 0xffff]++;
							state.talking |= 1 << (talker & 0xffff);
						}
					}
				}
				for (other_index = 0; other_index < k_variant_player_limit; other_index++)
				{
					if (!((word)state.talking & (1 << other_index)))
					{
						g_game_engine_local_state.talking_frames[user_index][other_index] = 0;
					}
				}
				state.users |= 1 << user_index;
			}
		}
	}
	short (*row)[k_variant_player_limit];

	for (user_index = 0, row = g_game_engine_local_state.talking_frames; user_index < k_player_slot_count; user_index++, row++)
	{
		if (!((word)state.users & (1 << user_index)))
		{
			memset(row, 0, sizeof(*row));
		}
	}
}

bool g_game_engine_clock_change_announced;

// Announce the first adjustment to the clock. An unadjusted reading enables the next announcement.
// @retail 0x162470
long game_engine_round_ticks_remaining(bool announce_changes)
{
	long time_limit = g_current_game->round_time_limit;
	long elapsed = FLOOR(g_game_time_globals->game_time - g_multiplayer_match_state->round_start_time, 0);
	long time_left = FLOOR(g_game_time_globals->ticks_per_second * time_limit - elapsed, 0);
	long unadjusted_ticks_left = time_left;

	time_left = g_game_engine_table[g_multiplayer_match_state->engine_index]->get_round_ticks_remaining(
		time_left, announce_changes, true);
	if (announce_changes)
	{
		if (time_left != unadjusted_ticks_left)
		{
			if (!g_game_engine_clock_change_announced)
			{
				s_event event;

				game_engine_event_initialize_inline(&event, _match_event_group, k_round_clock_adjustment_event);
				if (g_current_game->simulation_mode != _simulation_distributed_client)
				{
					simulation_event_send_game_engine(&event);
					game_engine_event_dispatch(&event);
				}
				g_game_engine_clock_change_announced = true;
			}
		}
		else
		{
			g_game_engine_clock_change_announced = false;
		}
	}
	return time_left;
}

// Checks for a player less than 10 units away moving faster than 1.5 units per second at less than 15 degrees
// from the direction to the object. Height is ignored. This can delay removal of abandoned items,
// but an ordinary weapon without ammunition gets no such protection.
// @retail 0x161cd0
bool object_has_approaching_player(long object_index)
{
	s_data_datum_iterator iterator;
	point3f position;
	bool result = false;

	object_get_world_position(object_index, &position);
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		long unit_index = ((s_player_datum *)iterator.datum)->unit_index;
		s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
		vector3f direction;
		vector3f velocity = unit->linear_velocity;
		point3f unit_position;

		object_get_world_position(unit_index, &unit_position);
		direction.i = position.x - unit_position.x;
		direction.j = position.y - unit_position.y;
		direction.k = 0.0f;
		velocity.k = 0.0f;
		if (direction.i * direction.i + direction.j * direction.j < k_approach_distance_squared &&
			velocity.i * velocity.i + velocity.j * velocity.j > k_approach_speed_squared &&
			vector3f_angle_between(&velocity, &direction) < k_approach_angle_radians)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Fades the name of the player whom a local player aims at. It appears in a quarter of a second. It goes in a
// second if the player aims at nobody, or in a quarter of a second for the name of another player, which
// follows once the old name is gone.
// @retail 0x161f30
void player_name_update_target_fade(long player_index)
{
	s_player_datum *player = game_engine_player_get(player_index);
	long target_index = NONE;
	long fast_step = real_to_long(k_name_fade_full / (g_game_time_globals->ticks_per_second * k_name_switch_seconds));
	long slow_step = real_to_long(k_name_fade_full / g_game_time_globals->ticks_per_second);
	if (player->user_index != NONE)
	{
		target_index = player_control_find_aimed_player(player->user_index);
	}
	if (player->name_target_index != target_index)
	{
		if (player->name_opacity > 0 && target_index == NONE)
		{
			player->name_opacity = player->name_opacity - slow_step > 0 ? player->name_opacity - slow_step : 0;
		}
		else if (player->name_opacity > 0 && target_index != NONE)
		{
			player->name_opacity = player->name_opacity - fast_step > 0 ? player->name_opacity - fast_step : 0;
		}
		if (player->name_opacity == 0)
		{
			player->name_target_index = target_index;
		}
	}
	else
	{
		long opacity = player->name_opacity;

		if (opacity + fast_step > k_aim_fade_ticks)
		{
			opacity = k_aim_fade_ticks;
		}
		else
		{
			opacity += fast_step;
		}
		player->name_opacity = (short)opacity;
	}
}

// A third distinct activity moves the queued one into view and takes its place in the queue.
// If the current activity is a hit, it stays in view and the old queued activity is discarded.
// Repeating the current activity refreshes its timer unless a hit is waiting behind it.
// @retail 0x1628f0
void player_marker_set_activity(long player_index, char state)
{
	long index = player_index & 0xffff;
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		long previous = info->waypoint_action;

		if (state == k_no_marker_activity)
		{
			info->waypoint_action = k_no_marker_activity;
			info->state_ticks = 0;
			info->next_state = k_no_marker_activity;
		}
		else if (info->waypoint_action == k_no_marker_activity)
		{
			info->waypoint_action = state;
			info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		else if (state != info->waypoint_action)
		{
			if (state != info->next_state)
			{
				if (info->next_state == k_no_marker_activity)
				{
					info->next_state = state;
				}
				else
				{
					if (info->waypoint_action != k_marker_activity_damaged)
					{
						info->waypoint_action = info->next_state;
						info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
					}
					info->next_state = state;
				}
			}
		}
		else if (state == k_marker_activity_damaged || info->next_state != k_marker_activity_damaged)
		{
			info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_marker_activity_seconds);
		}
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, k_marker_activity_changed);
			}
		}
	}
}

// Announce the boot request before looking up the betrayer's machine. Only the host can carry it out.
// @retail 0x162d00
void game_engine_boot_player(long player_index)
{
	s_player_datum *player = (s_player_datum *)datum_get_inlined(g_player_records, player_index);

	if (player)
	{
		s_event event;
		c_network_game_session *session;
		long member_index;

		game_engine_event_initialize_inline(&event, _match_event_group, k_boot_player_event);
		game_engine_event_set_effect_player_inline(&event, player_index);
		game_engine_event_send_inline(&event);
		session = g_simulation_session_tracker->session;
		member_index = network_session_find_member_by_machine(session, (s_machine_address const *)&player->machine_address);
		if (member_index != NONE)
		{
			network_session_host_boot_member(session, member_index);
		}
	}
}

/* a kill plane of the scenario: what falls below its height is lost */
struct s_scenario_kill_plane_height
{
	byte unknown00[8];
	real height;
};

struct s_scenario_kill_planes_view
{
	byte unknown000[0x318];
	long kill_plane_count;
	s_scenario_kill_plane_height *kill_planes;
};

/* Tests the item's carried position against the first kill plane. A zero height disables the test.
   The item index check rejects zero, not NONE. */
// @retail 0x162b90
bool item_is_below_kill_plane(long item_index)
{
	bool result = false;
	s_scenario_kill_planes_view *scenario = (s_scenario_kill_planes_view *)g_scenario;

	if (scenario->kill_plane_count > 0)
	{
		s_scenario_kill_plane_height *kill_plane = scenario->kill_planes;

		if (kill_plane->height != 0.0f && item_index)
		{
			point3f position;

			item_get_carried_position(item_index, &position);
			if (kill_plane->height > position.z)
			{
				result = true;
			}
		}
	}
	return result;
}

enum
{
	k_scoreboard_width = 0x10c,
	k_scoreboard_half_width = k_scoreboard_width / 2,
	k_team_name_space = k_scoreboard_width - k_connection_column_width - k_place_column_width,
	k_player_name_space = k_team_name_space - k_player_icon_width,
	k_scoreboard_row_height = 0x14,
	k_column_heading_offset = 0x18,
	k_heading_rows = 2,
	k_heading_height = k_column_heading_offset + k_scoreboard_row_height,
	k_team_section_gap = 0x15,
	k_scoreboard_font = 6,
	k_scoreboard_default_justification = 0,
	k_scoreboard_alternate_justification = 2,
	k_scoreboard_name_label = 0x7000105,
	k_scoreboard_rounds_label = 0x70000fd,
	k_scoreboard_score_label = 0x8000102,
	_score_icon_player = 0,
	_score_icon_dead = 1,
	_score_icon_none = 2,
	k_initial_connection_quality = 1
};

#define k_row_background_opacity 0.25f
#define k_row_text_color_weight 0.3f
#define k_row_text_white_weight 0.7f
#define k_inactive_text_scale 0.4f
#define k_row_fade_delay 0.5f
#define k_row_fade_rate 2.0f
#define k_heading_background_gray 0.125f

/* The score column shows points or time, depending on the game. */
struct s_game_engine_score_row
{
	s_text_widget_a place;
	s_text_widget_b name;
	s_text_widget_a rounds_won;
	s_text_widget_a score_value;
};

/* The first two switches of s_game_engine_scoreboard select the team columns. */
struct s_score_row_columns
{
	bool score_value;
	bool rounds_won;
};

// The team name fills the space left by the enabled columns. Dim teams with no players left.
// @retail 0x1600f0
void game_engine_score_row_build(short const *position, s_score_row_columns const *columns, color3f const *color, real alpha,
	word const *name, long place, long rounds_won, long score_value, bool dim, s_game_engine_score_row *row)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	color4f row_background;
	color4f row_text_color;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word score_text[k_engine_text_capacity];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->rounds_won ? k_rounds_column_width : 0;
	score_width = columns->score_value ? k_score_column_width : 0;
	name_width = k_team_name_space - score_width - rounds_won_width;
	row_background.alpha = alpha * k_row_background_opacity;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	row_text_color.alpha = alpha;
	row_text_color.red = color->red * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.green = color->green * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.blue = color->blue * k_row_text_color_weight + k_row_text_white_weight;
	if (dim)
	{
		row_text_color.red *= k_inactive_text_scale;
		row_text_color.green *= k_inactive_text_scale;
		row_text_color.blue *= k_inactive_text_scale;
	}

	text_buffer_format(&buffer, (const word *)L"%d", place);
	bounds.left = position[0];
	bounds.top = position[1];
	bounds.right = bounds.left + k_place_column_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->place.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);

	bounds.left = position[0] + k_place_column_width;
	bounds.top = position[1];
	bounds.right = bounds.left + (short)name_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->name.initialize(&bounds, &row_background, &row_text_color, name, k_scoreboard_label_capacity, false);

	// Suppress the entire cell in a single round.
	if (rounds_won_width)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position[0] + (short)name_width + k_place_column_width;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->rounds_won.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	// Ball, hill and territories scores measure time held.
	if (score_width)
	{
		long mode = g_current_game->engine_index;

		if (mode >= _match_engine_oddball && (mode <= _match_engine_king_of_the_hill || mode == _match_engine_territories))
		{
			game_engine_format_time(score_value, score_text);
		}
		else
		{
			unicode_string_format(score_text, (const word *)L"%d", score_value);
		}
		bounds.left = position[0] + (short)rounds_won_width + (short)name_width + k_place_column_width;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->score_value.initialize(&bounds, &row_background, &row_text_color, score_text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->score_value.valid = false;
	}
}

/* a player's row of the scoreboard, with the player's icon and the quality of the connection */
struct s_game_engine_player_row
{
	s_text_widget_a place;
	s_text_widget_a icon;
	s_text_widget_b name;
	s_text_widget_a rounds_won;
	s_text_widget_a score_value;
	s_text_widget_c connection;
};

/* The third switch controls rounds won in individual player rows. */
struct s_player_row_columns
{
	bool score_value;
	bool team_rounds_won;
	bool player_rounds_won;
};

struct s_player_connection_statistics
{
	byte unknown00[8];
	word values[4];
};

/* the multiplayer globals, with the connection statistics of each player */
struct s_multiplayer_match_state_connections_view
{
	byte unknown000[0x6dc];
	s_player_connection_statistics connections[k_variant_player_limit];
};

// A player without a team keeps only the name and any connection indicator.
// @retail 0x1603f0
void game_engine_player_row_build(short const *position, real alpha, long player_index, word const *name, long place,
	long rounds_won, long score_value, bool hide_connection, bool show_death_icon, bool hide_ranking, color3f const *color, bool dim,
	s_game_engine_player_row *row, s_player_row_columns const *columns)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	long quality;
	color4f row_background;
	color4f row_text_color;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word name_text[k_engine_text_capacity];
	word parsed_name[k_engine_text_capacity];
	word score_text[k_engine_text_capacity];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->player_rounds_won ? k_rounds_column_width : 0;
	score_width = columns->score_value ? k_score_column_width : 0;
	name_width = k_player_name_space - score_width - rounds_won_width;
	row_background.alpha = alpha * k_row_background_opacity;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	row_text_color.alpha = alpha;
	row_text_color.red = color->red * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.green = color->green * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.blue = color->blue * k_row_text_color_weight + k_row_text_white_weight;
	if (dim)
	{
		row_text_color.red *= k_inactive_text_scale;
		row_text_color.green *= k_inactive_text_scale;
		row_text_color.blue *= k_inactive_text_scale;
	}

	// Leave the place blank until the player has a team.
	if (!hide_ranking)
	{
		text_buffer_format(&buffer, (const word *)L"%d", place);
		bounds.left = position[0];
		bounds.top = position[1];
		bounds.right = bounds.left + k_place_column_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->place.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->place.valid = false;
	}

	// The icon widget uses its first character to select a bitmap.
	if (!hide_ranking)
	{
		bounds.left = position[0] + k_place_column_width;
		bounds.top = position[1];
		bounds.right = bounds.left + k_player_icon_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->icon.initialize(&bounds, &row_background, &row_text_color, (const word *)L"", 1, false);
		if (show_death_icon && game_engine_is_round_active())
			row->icon.text[0] = _score_icon_dead;
		else
			row->icon.text[0] = dim ? _score_icon_none : _score_icon_player;
		*(long *)row->icon.icon_player_index = player_index;
		row->icon.text_color.alpha = alpha;
	}
	else
	{
		row->icon.valid = false;
	}

	// Expand substitutions before measuring out the name cell.
	name_text[0] = 0;
	unicode_string_copy(name_text, name, k_engine_text_capacity);
	unicode_string_copy(parsed_name, name_text, k_engine_text_capacity);
	parse_text_substitutions(parsed_name, k_engine_text_capacity);
	unicode_string_copy(name_text, parsed_name, k_engine_text_capacity);
	/* The name width stays a long when computing the name and rounds cell bounds to match the original's code. */
	bounds.left = position[0] + k_player_name_offset;
	bounds.top = position[1];
	bounds.right = bounds.left + name_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->name.initialize(&bounds, &row_background, &row_text_color, name_text, k_scoreboard_label_capacity, false);

	// Individual games can give each player a rounds column.
	if (rounds_won_width && !hide_ranking)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position[0] + name_width + k_player_name_offset;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->rounds_won.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	if (score_width && !hide_ranking)
	{
		game_engine_score_to_text(score_value, score_text);
		bounds.left = position[0] + (short)name_width + (short)rounds_won_width + k_player_name_offset;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->score_value.initialize(&bounds, &row_background, &row_text_color, score_text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->score_value.valid = false;
	}

	// Show connection bars only in an online session with more than one member.
	row->connection.valid = false;
	if (!hide_connection)
	{
		quality = k_initial_connection_quality;
		if (simulation_connection_get_quality(
			&((s_multiplayer_match_state_connections_view *)g_multiplayer_match_state)->connections[player_index & 0xffff],
			&quality))
		{
			bounds.left = position[0] + (short)score_width + (short)name_width + (short)rounds_won_width + k_player_name_offset;
			bounds.top = position[1];
			bounds.right = bounds.left + k_connection_column_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			row->connection.initialize(&bounds, &row_background, &row_text_color, (const word *)L"",
				k_scoreboard_connection_capacity, true);
			row->connection.text[0] = (word)quality;
			row->connection.text_color.alpha = alpha;
		}
	}
}

struct s_event_name_buffer
{
	word text[k_engine_text_capacity];
	void game_engine_event_team_name(long team);
};

/* a player's row; selected marks the player whose view the scoreboard is drawn in */
struct s_scoreboard_player_entry
{
	s_game_engine_player_row row;
	bool selected;
	byte padding1c5[3];
};

/* Team and player rows have separate switches for the rounds won column. */
struct s_game_engine_scoreboard
{
	bool score_value;
	bool rounds_won;
	bool player_rounds_won;
	byte padding03;
	s_text_widget_d title;
	s_text_widget_b place;
	s_text_widget_b name;
	s_text_widget_b rounds_won_label;
	s_text_widget_b score_value_label;
	s_text_widget_b unused_header_cell;
	s_game_engine_score_row teams[k_variant_team_limit];
	long team_count;
	s_scoreboard_player_entry players[k_variant_player_limit];
	long player_count;
};

struct s_short_point2d
{
	short x;
	short y;
};

/* Shows the rounds won if the options have more than one round, for the players only without teams. */
PRIVATE __forceinline void score_panel_set_score_columns(s_game_engine_scoreboard *panel)
{
	if (g_current_game->round_limit)
	{
		panel->rounds_won = true;
		panel->player_rounds_won = !game_engine_is_team_game();
	}
	else
	{
		panel->rounds_won = false;
		panel->player_rounds_won = false;
	}
}

// Keep the byte stride from the header. Direct team indexing changes the compiler's address calculation.
#define SCOREBOARD_TEAM_SCORES(scores, team) \
	((s_statborg_team *)((byte *)(scores) + (team) * sizeof(s_statborg_team) + offsetof(s_statborg, teams)))

/* Centers the scoreboard horizontally and limits scrolling to the rows beyond the view. As alpha
   rises from 0 to 1, rows fade in from top to bottom. The finish countdown switches the display from
   this round's scores to totals across rounds. */
// @retail 0x1608e0
void __stdcall game_engine_scoreboard_build(long player_index, s_game_engine_scoreboard *panel, real alpha)
{
	s_player_datum *local_player =
		&((s_player_datum *)g_player_records->data)[player_index & 0xffff];
	s_statborg *scores = NULL;
	if (game_engine_get())
		scores = &game_engine_multiplayer_state()->statborg;

	// Rank by round score during play and by totals at the end of the game.
	s_score_display display;
	game_engine_build_standings(&display, g_current_game->finish_countdown_started != false, true);
	long total_rows = display.team_count + display.player_count + k_heading_rows;
	long height = (display.team_count ? k_team_section_gap : 0) +
		(display.team_count + display.player_count) * k_scoreboard_row_height + k_heading_height;

	// Single-point rounds need only a win count until the final standings.
	if (g_current_game->finish_countdown_started)
	{
		panel->score_value = true;
		score_panel_set_score_columns(panel);
	}
	else
	{
		panel->score_value = g_current_game->score_to_win != 1;
		score_panel_set_score_columns(panel);
	}

	// Center the board and clamp this local player's scroll position.
	short width = (short)(g_render_view_storage.camera.inner_bounds.right - g_render_view_storage.camera.inner_bounds.left);
	long screen_height = (short)(g_render_view_storage.camera.inner_bounds.bottom - g_render_view_storage.camera.inner_bounds.top);
	s_short_point2d origin;
	origin.x = (short)(width / 2 - g_render_view_storage.camera.left + g_render_view_storage.camera.inner_bounds.left - k_scoreboard_half_width);
	if (height < screen_height)
		g_game_engine_local_state.scoreboard_scroll[local_player->user_index] = 0.0f;
	else
		g_game_engine_local_state.scoreboard_scroll[local_player->user_index] =
			PIN(g_game_engine_local_state.scoreboard_scroll[local_player->user_index], 0.0f, (real)(height - screen_height));
	origin.y = (short)(g_render_view_storage.camera.inner_bounds.top -
		(long)g_game_engine_local_state.scoreboard_scroll[local_player->user_index] - g_render_view_storage.camera.top);
	s_short_point2d row_position = origin;
	long row_number = 0;

	// The local status message doubles as the title.
	word title[k_scoreboard_title_capacity];
	{
		color4f title_background = { 0.0f, 0.0f, 0.0f, 0.0f };
		color4f title_color;
		real title_fraction = (real)row_number / (real)total_rows;
		title_color.alpha = PIN((alpha - title_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		title_color.red = 1.0f;
		title_color.green = 1.0f;
		title_color.blue = 1.0f;
		game_engine_get_status_text(player_index, title, k_scoreboard_title_capacity, 0);
		short_rectangle2d title_bounds;
		title_bounds.left = origin.x;
		title_bounds.right = origin.x + k_scoreboard_width;
		title_bounds.top = origin.y;
		title_bounds.bottom = origin.y + k_scoreboard_row_height;
		panel->title.initialize(&title_bounds, &title_background, &title_color, title, k_scoreboard_title_capacity, false);
	}
	++row_number;

	// Use the space left by hidden columns for the name heading.
	row_position.y = origin.y + k_column_heading_offset;
	word text[k_engine_text_capacity];
	{
		real header_fraction = (real)row_number / (real)total_rows;
		real header_alpha = PIN((alpha - header_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		++row_number;
		color4f header_background;
		header_background.alpha = header_alpha;
		header_background.red = k_heading_background_gray;
		header_background.green = k_heading_background_gray;
		header_background.blue = k_heading_background_gray;
		color4f header_color;
		header_color.alpha = header_alpha;
		header_color.red = 1.0f;
		header_color.green = 1.0f;
		header_color.blue = 1.0f;
		long name_width = k_team_name_space -
			(panel->rounds_won || panel->player_rounds_won ? k_rounds_column_width : 0) -
			(panel->score_value ? k_score_column_width : 0);
		long score_width = panel->score_value ? k_score_column_width : 0;
		long rounds_won_width = panel->rounds_won || panel->player_rounds_won ? k_rounds_column_width : 0;
		text[0] = 0;
		short_rectangle2d bounds;
		bounds.left = row_position.x;
		bounds.top = row_position.y;
		bounds.right = bounds.left + k_place_column_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		panel->place.initialize(&bounds, &header_background, &header_color, (word const *)L"", k_scoreboard_label_capacity, false);
		bounds.left = row_position.x + k_place_column_width;
		bounds.top = row_position.y;
		bounds.right = bounds.left + (short)name_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		game_engine_get_localized_text(k_scoreboard_name_label, text);
		panel->name.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, false);
		if (rounds_won_width)
		{
			bounds.left = row_position.x + (short)name_width + k_place_column_width;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)rounds_won_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			game_engine_get_localized_text(k_scoreboard_rounds_label, text);
			panel->rounds_won_label.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, true);
		}
		else
			panel->rounds_won_label.valid = false;
		if (score_width)
		{
			bounds.left = row_position.x + (short)rounds_won_width + (short)name_width + k_place_column_width;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)score_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			game_engine_get_localized_text(k_scoreboard_score_label, text);
			panel->score_value_label.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, true);
		}
		else
			panel->score_value_label.valid = false;
	}
	panel->unused_header_cell.valid = false;

	// List teams in rank order. Keep empty teams visible in a dimmer color.
	for (long team_row = 0; team_row < display.team_count; ++team_row)
	{
		long team = display.teams[team_row];
		real row_fraction = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		s_event_name_buffer name;
		name.text[0] = 0;
		++row_number;
		name.game_engine_event_team_name(team);
		row_position.y += k_scoreboard_row_height;
		color3f color;
		color = team_get_color((short)team);
		short score_value;
		if (g_current_game->finish_countdown_started)
			score_value = SCOREBOARD_TEAM_SCORES(scores, team)->total_score;
		else
			score_value = SCOREBOARD_TEAM_SCORES(scores, team)->round_score;
		bool active = false;
		if (game_engine_is_team_game() && team >= 0 && team < k_variant_team_limit)
			active = (g_multiplayer_match_state->playing_teams & (1 << team)) != 0;
		game_engine_score_row_build(&row_position.x, (s_score_row_columns const *)panel, &color, row_alpha, name.text,
			display.team_ranks[team_row] / 2 + 1, SCOREBOARD_TEAM_SCORES(scores, team)->rounds_won, score_value,
			!active, &panel->teams[team_row]);
	}
	panel->team_count = display.team_count;

	// Separate the two lists only when there are teams.
	if (panel->team_count)
		row_position.y += k_team_section_gap;
	for (long player_row = 0; player_row < display.player_count; ++player_row)
	{
		long row_player = display.players[player_row];
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (row_player & 0xffff) * sizeof(s_player_datum));
		real row_fraction = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		++row_number;
		long place = display.player_ranks[player_row] / 2 + 1;
		bool dim = false;

		// In a team game the place belongs to the team. Keep byte addressing here and for
		// appearance so the compiler forms both addresses from the same player base.
		char const &team = *(char *)((byte *)player + offsetof(s_player_datum, team));
		if (game_engine_is_team_game() && team != NONE)
		{
			for (long team_row = 0; team_row < display.team_count; ++team_row)
				if (team == display.teams[team_row])
				{
					place = display.team_ranks[team_row] / 2 + 1;
					break;
				}
		}

		// A player with no team gets white. Otherwise use the team color or, in individual play, the player's own.
		color3f colors[k_appearance_colors];
		player_get_appearance_colors(game_engine_is_team_game() ? team : NONE, team == NONE,
			(s_player_appearance *)((byte *)player + offsetof(s_player_datum, appearance)), colors);
		color3f color = colors[0];
		word flags = player->flags_word;
		if ((flags & k_player_has_left_flag) || !(flags & k_player_connected_flag) ||
			player_is_out_of_lives(row_player) || team == NONE)
			dim = true;
		row_position.y += k_scoreboard_row_height;
		s_player_row_columns *columns = (s_player_row_columns *)panel;
		game_engine_player_row_build(&row_position.x, row_alpha, row_player, player->name, place,
			scores->players[row_player & 0xffff].rounds_won,
			g_current_game->finish_countdown_started ?
				scores->players[row_player & 0xffff].total_score : scores->players[row_player & 0xffff].round_score,
			(bool)((flags >> k_player_has_left_bit) & 1),
			team != NONE && player->unit_index == NONE && !(flags & k_player_has_left_flag),
			team == NONE,
			&color, dim, &panel->players[player_row].row, columns);
		panel->players[player_row].selected = row_player == player_index;
	}
	panel->player_count = display.player_count;
}

#undef SCOREBOARD_TEAM_SCORES

CHECK_SIZE(s_player_appearance, s_player_datum::k_appearance_size);
CHECK_OFFSET(s_game_engine_player_row, icon, 0x48);
CHECK_OFFSET(s_game_engine_player_row, name, 0x90);
CHECK_OFFSET(s_game_engine_player_row, rounds_won, 0xf4);
CHECK_OFFSET(s_game_engine_player_row, score_value, 0x13c);
CHECK_OFFSET(s_game_engine_player_row, connection, 0x184);
CHECK_OFFSET(s_scoreboard_player_entry, selected, 0x1c4);

struct s_engine_border_state;
void score_panel_draw_row_border(s_engine_border_state const *state);

/* The cells differ only in how many characters they hold. Their valid byte follows the text. */
PRIVATE __forceinline bool scoreboard_cell_is_valid(s_text_widget_a const *cell, long capacity)
{
	return *(bool const *)&cell->text[capacity];
}

PRIVATE __forceinline void scoreboard_draw_cell_background(s_text_widget_a const *cell, long capacity)
{
	if (scoreboard_cell_is_valid(cell, capacity))
		solid_rectangle_draw(&cell->bounds, &cell->background_color);
}

PRIVATE __forceinline void scoreboard_draw_cell_text(s_text_widget_a const *cell, long capacity)
{
	if (scoreboard_cell_is_valid(cell, capacity))
	{
		g_text_draw_state.style = NONE;
		g_text_draw_state.flags = 0;
		g_text_draw_state.justification = cell->centered ?
			k_scoreboard_alternate_justification : k_scoreboard_default_justification;
		text_set_color(&cell->text_color);
		text_draw_string(&cell->text_bounds, cell->text, NULL, NULL, 0, 1.0f, 0, NULL);
	}
}

#define DRAW_CELL_BACKGROUND(cell) scoreboard_draw_cell_background((s_text_widget_a const *)&(cell), sizeof((cell).text) / sizeof(word))
#define DRAW_CELL_TEXT(cell) scoreboard_draw_cell_text((s_text_widget_a const *)&(cell), sizeof((cell).text) / sizeof(word))

// Draws icons first, then header and team backgrounds. Each player row gets its backgrounds and
// connection bars, with a border around the local player's row. Text comes last in font 6 with a
// black shadow if the shadow color is available.
// @retail 0x161420
void game_engine_scoreboard_draw(long player_index, real alpha)
{
	s_game_engine_scoreboard panel;
	game_engine_scoreboard_build(player_index, &panel, alpha);
	for (long i = 0; i < panel.player_count; ++i)
		score_row_draw_icon(&panel.players[i].row.icon);

	// Lay down the headings and team backgrounds before drawing player rows.
	solid_rectangle_begin();
	s_game_engine_scoreboard const *board = &panel;
	DRAW_CELL_BACKGROUND(board->place);
	DRAW_CELL_BACKGROUND(board->name);
	DRAW_CELL_BACKGROUND(board->rounds_won_label);
	DRAW_CELL_BACKGROUND(board->score_value_label);
	DRAW_CELL_BACKGROUND(board->unused_header_cell);
	for (long team = 0; team < panel.team_count; ++team)
	{
		DRAW_CELL_BACKGROUND(panel.teams[team].place);
		DRAW_CELL_BACKGROUND(panel.teams[team].name);
		DRAW_CELL_BACKGROUND(panel.teams[team].rounds_won);
		DRAW_CELL_BACKGROUND(panel.teams[team].score_value);
	}
	for (long player = 0; player < panel.player_count; ++player)
	{
		s_scoreboard_player_entry const *entry = &panel.players[player];

		// A missing icon leaves a cell for the background to fill.
		if (*(short const *)&entry->row.icon.text[0] == _score_icon_none)
			DRAW_CELL_BACKGROUND(entry->row.icon);
		DRAW_CELL_BACKGROUND(entry->row.place);
		DRAW_CELL_BACKGROUND(entry->row.name);
		DRAW_CELL_BACKGROUND(entry->row.rounds_won);
		DRAW_CELL_BACKGROUND(entry->row.score_value);
		DRAW_CELL_BACKGROUND(entry->row.connection);
		connection_widget_draw(&entry->row.connection);
		// The row selection flag is read at a byte offset from the entry base to match the original's code.
		if (((byte const *)entry)[offsetof(s_scoreboard_player_entry, selected)])
			score_panel_draw_row_border((s_engine_border_state const *)entry);
	}

	// Use a common font and shadow for every text cell.
	s_default_color_view const *backdrop_tint = g_color_argb_black;
	color4f const *label_tint = g_color_argb_white;
	font_get(g_font_index_table[k_scoreboard_font]);
	g_text_draw_state.font = k_scoreboard_font;
	text_set_color(label_tint);
	if (backdrop_tint)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *(color4f const *)backdrop_tint;
	}
	else
		g_text_draw_state.shadow = false;
	g_text_draw_state.style = NONE;
	g_text_draw_state.justification = k_scoreboard_default_justification;
	g_text_draw_state.flags = 0;

	// Paint the labels over the backgrounds and connection bars.
	DRAW_CELL_TEXT(board->title);
	DRAW_CELL_TEXT(board->place);
	DRAW_CELL_TEXT(board->name);
	DRAW_CELL_TEXT(board->rounds_won_label);
	DRAW_CELL_TEXT(board->score_value_label);
	for (long team = 0; team < panel.team_count; ++team)
	{
		DRAW_CELL_TEXT(panel.teams[team].place);
		DRAW_CELL_TEXT(panel.teams[team].name);
		DRAW_CELL_TEXT(panel.teams[team].rounds_won);
		DRAW_CELL_TEXT(panel.teams[team].score_value);
	}
	for (long player = 0; player < panel.player_count; ++player)
	{
		DRAW_CELL_TEXT(panel.players[player].row.place);
		DRAW_CELL_TEXT(panel.players[player].row.name);
		DRAW_CELL_TEXT(panel.players[player].row.rounds_won);
		DRAW_CELL_TEXT(panel.players[player].row.score_value);
		DRAW_CELL_TEXT(panel.players[player].row.connection);
	}
}

